#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "spotify_source.hpp"

#include <Windows.h>
#include <wincodec.h>
#include <winrt/Windows.Web.Http.h>
#include <winrt/Windows.Web.Http.Headers.h>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <string_view>

#pragma comment(lib, "windowsapp.lib")


namespace
{
	using namespace winrt::Windows::Media::Control;

	constexpr auto poll_interval = std::chrono::milliseconds(400);
	constexpr int artwork_max_size = 640;
	constexpr const char* lyrics_user_agent =
		"OneStep/1.0 (local overlay; https://lrclib.net)";

	// ---------------------------------------------------------------- helpers

	bool contains_ignore_case(const winrt::hstring& haystack, const char* needle)
	{
		const std::string lowered = winrt::to_string(haystack);
		std::string subject = lowered;
		std::string pattern = needle;
		std::transform(subject.begin(), subject.end(), subject.begin(),
			[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		std::transform(pattern.begin(), pattern.end(), pattern.begin(),
			[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return subject.find(pattern) != std::string::npos;
	}

	bool is_spotify_session(const GlobalSystemMediaTransportControlsSession& session)
	{
		if (!session) return false;
		try
		{
			const auto id = session.SourceAppUserModelId();
			if (contains_ignore_case(id, "spotify")) return true;
		}
		catch (...) {}
		return false;
	}

	void trim(std::string& value)
	{
		const auto first = value.find_first_not_of(" \t\r\n");
		if (first == std::string::npos) { value.clear(); return; }
		const auto last = value.find_last_not_of(" \t\r\n");
		value = value.substr(first, last - first + 1);
	}

	std::string url_encode(std::string_view value)
	{
		static const char* digits = "0123456789ABCDEF";
		std::string encoded;
		encoded.reserve(value.size() * 3);
		for (const unsigned char character : value)
		{
			const bool unreserved =
				(character >= 'A' && character <= 'Z') ||
				(character >= 'a' && character <= 'z') ||
				(character >= '0' && character <= '9') ||
				character == '-' || character == '_' || character == '.' || character == '~';
			if (unreserved) encoded.push_back(static_cast<char>(character));
			else
			{
				encoded.push_back('%');
				encoded.push_back(digits[character >> 4]);
				encoded.push_back(digits[character & 0x0F]);
			}
		}
		return encoded;
	}

    // Cancelable WinRT HTTP and media operations; no completion callbacks outlive the DLL.
    template<class Operation, class Cancelled>
    auto await_result(const Operation& operation, Cancelled&& cancelled,
        std::chrono::steady_clock::time_point deadline)
    {
        using winrt::Windows::Foundation::AsyncStatus;
        while (operation.Status()==AsyncStatus::Started) {
            if (cancelled() || std::chrono::steady_clock::now()>=deadline) {
                operation.Cancel();
                throw winrt::hresult_canceled();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        if (cancelled() || std::chrono::steady_clock::now()>=deadline) {
            operation.Cancel();
            throw winrt::hresult_canceled();
        }
        return operation.GetResults();
    }

#include "spotify_lyrics.inl"
}

modules::spotify::source& modules::spotify::source::instance()
{
	static source singleton;
	return singleton;
}

modules::spotify::source::~source() { shutdown(); }

bool modules::spotify::source::cancelled(std::uint64_t epoch) const
{
    return closing.load(std::memory_order_acquire) || !running.load(std::memory_order_acquire) ||
        generation.load(std::memory_order_acquire)!=epoch;
}

void modules::spotify::source::start(bool enable_lyrics)
{
    std::lock_guard lifecycle(lifecycle_mutex);
    std::lock_guard wake(wake_mutex);
    if (closing.load(std::memory_order_acquire)) return;
    lyrics_enabled.store(enable_lyrics,std::memory_order_relaxed);
    if (running.load(std::memory_order_acquire)) return;
    const auto now=std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    if (now<retry_after_ns.load(std::memory_order_acquire)) return;
    ++generation;
    running.store(true,std::memory_order_release);
    refresh_requested.store(true,std::memory_order_release);
    try {
        if (worker_thread.joinable() && worker_finished.load(std::memory_order_acquire)) worker_thread.join();
        if (!worker_thread.joinable()) {
            worker_finished.store(false,std::memory_order_release);
            worker_thread=std::thread([this] { worker(); });
        }
    } catch (...) {
        const auto failures=(std::min)(startup_failures.fetch_add(1)+1,6u);
        const auto delay=(std::min)(250u << (failures-1),5000u);
        retry_after_ns.store(now+static_cast<std::int64_t>(delay)*1000000,std::memory_order_release);
        worker_finished.store(true,std::memory_order_release); running.store(false,std::memory_order_release);
    }
    wake_signal.notify_all();
}

void modules::spotify::source::stop()
{
    std::lock_guard lifecycle(lifecycle_mutex);
    {
        std::lock_guard wake(wake_mutex);
        running.store(false,std::memory_order_release);
        ++generation;
        wake_signal.notify_all();
    }
    std::lock_guard lock(state_mutex);
    const auto revision=state.artwork_revision;
    state=now_playing{};
    state.artwork_revision=revision;
}

void modules::spotify::source::shutdown()
{
    std::lock_guard lifecycle(lifecycle_mutex);
    {
        std::lock_guard wake(wake_mutex);
        closing.store(true,std::memory_order_release);
        running.store(false,std::memory_order_release);
        ++generation;
        wake_signal.notify_all();
    }
    if (worker_thread.joinable()) worker_thread.join();
    std::lock_guard lock(state_mutex);
    state=now_playing{};
}

void modules::spotify::source::set_lyrics_enabled(bool enable_lyrics)
{
	std::lock_guard wake(wake_mutex);
	if (lyrics_enabled.exchange(enable_lyrics, std::memory_order_relaxed) == enable_lyrics) return;
	refresh_requested.store(true, std::memory_order_release);
	wake_signal.notify_all();
}

modules::spotify::now_playing modules::spotify::source::snapshot() const
{
	std::lock_guard lock(state_mutex);
	now_playing copy = state;
	copy.extrapolate(std::chrono::steady_clock::now());

	return copy;
}

void modules::spotify::source::publish(now_playing& local,std::uint64_t epoch)
{
    std::lock_guard lock(state_mutex);
    if (!cancelled(epoch)) {
        state=local;
        if (!lyrics_enabled.load(std::memory_order_relaxed)) { state.lyrics.clear(); state.lyrics_loaded=false; }
    }
}

struct modules::spotify::source::poll_state
{
    GlobalSystemMediaTransportControlsSessionManager manager{nullptr};
    GlobalSystemMediaTransportControlsSession selected{nullptr};
    GlobalSystemMediaTransportControlsSessionMediaProperties properties{nullptr};
    std::chrono::steady_clock::time_point metadata_due{};
    double previous_position=0,previous_duration=0;
};

void modules::spotify::source::worker()
{
    struct completion {
        std::atomic_bool& flag;
        std::atomic_bool& active;
        bool failed=false;
        ~completion() {
            flag.store(true,std::memory_order_release);
            if (failed) active.store(false,std::memory_order_release);
        }
    } done{worker_finished,running};
    try { winrt::init_apartment(winrt::apartment_type::multi_threaded); }
    catch (...) {
        const auto failures=(std::min)(startup_failures.fetch_add(1)+1,6u);
        const auto delay=(std::min)(250u << (failures-1),5000u);
        const auto now=std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        retry_after_ns.store(now+static_cast<std::int64_t>(delay)*1000000,std::memory_order_release);
        done.failed=true; return;
    }
    startup_failures.store(0,std::memory_order_release);
    retry_after_ns.store(0,std::memory_order_release);
    {
        poll_state cache;
        now_playing local;
        std::string active_key;
        std::uint64_t epoch=0;
        while (!closing.load(std::memory_order_acquire)) {
            {
                std::unique_lock lock(wake_mutex);
                wake_signal.wait_for(lock,poll_interval,[&] {
                    return closing.load(std::memory_order_acquire) ||
                        (running.load(std::memory_order_acquire) && refresh_requested.load(std::memory_order_acquire));
                });
            }
            if (closing.load(std::memory_order_acquire)) break;
            if (!running.load(std::memory_order_acquire)) {
                cache={}; local={}; active_key.clear();
                std::unique_lock lock(wake_mutex);
                wake_signal.wait(lock,[&] { return closing.load(std::memory_order_acquire) || running.load(std::memory_order_acquire); });
                continue;
            }
            const auto next_epoch=generation.load(std::memory_order_acquire);
            if (epoch!=next_epoch) {
                epoch=next_epoch; cache={}; active_key.clear();
                const auto revision=local.artwork_revision;
                local={}; local.artwork_revision=revision;
                // Preserve monotonic GPU revisions across disabled periods.
                std::lock_guard lock(state_mutex);
                local.artwork_revision=(std::max)(local.artwork_revision,state.artwork_revision);
            }
            refresh_requested.store(false,std::memory_order_release);
            try { poll(local,active_key,cache,epoch); publish(local,epoch); }
            catch (...) {
                if (!cancelled(epoch)) { local.active=false; publish(local,epoch); }
                cache={}; active_key.clear();
            }
        }
    } // Release all WinRT objects in their owning apartment.
    winrt::uninit_apartment();
}

void modules::spotify::source::poll(now_playing& local,std::string& active_key,poll_state& cache,std::uint64_t epoch)
{
    const auto aborted=[&] { return cancelled(epoch); };
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    if (!cache.manager) cache.manager=await_result(GlobalSystemMediaTransportControlsSessionManager::RequestAsync(),aborted,deadline);
    const auto& manager=cache.manager;

	GlobalSystemMediaTransportControlsSession session{ nullptr };
	if (const auto current = manager.GetCurrentSession())
	{
		if (is_spotify_session(current)) session = current;
	}
	if (!session)
	{
		for (const auto& candidate : manager.GetSessions())
		{
			if (is_spotify_session(candidate)) { session = candidate; break; }
		}
	}
	// Fallback 1: Use current active session
	if (!session)
	{
		try
		{
			if (const auto current = manager.GetCurrentSession())
				session = current;
		}
		catch (...) {}
	}
	// Fallback 2: Find any candidate session that is currently playing
	if (!session)
	{
		try
		{
			for (const auto& candidate : manager.GetSessions())
			{
				if (candidate && candidate.GetPlaybackInfo().PlaybackStatus() ==
					GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing)
				{
					session = candidate;
					break;
				}
			}
		}
		catch (...) {}
	}
	// Fallback 3: Take first available session
	if (!session)
	{
		try
		{
			auto sessions = manager.GetSessions();
			if (sessions.Size() > 0)
				session = sessions.GetAt(0);
		}
		catch (...) {}
	}

	if (!session)
	{
		local.active = false;
		local.playing = false;
        active_key.clear(); cache.selected=nullptr; cache.properties=nullptr;
        local.artwork.clear(); local.lyrics.clear();
        return;
    }

    const bool session_changed=cache.selected!=session;
    const auto timeline_before=session.GetTimelineProperties();
    const double base_position=static_cast<double>(timeline_before.Position().count())/1e7;
    const double duration=static_cast<double>(timeline_before.EndTime().count())/1e7;
    const auto now=std::chrono::steady_clock::now();
    // Retain the manager and metadata. Timeline/playback remain live every poll;
    // periodic fallback also catches title changes with identical durations.
    if (!cache.properties || cache.selected!=session || now>=cache.metadata_due ||
        std::abs(duration-cache.previous_duration)>.01 || base_position+1.<cache.previous_position) {
        cache.properties=await_result(session.TryGetMediaPropertiesAsync(),aborted,deadline);
        cache.selected=session;
        cache.metadata_due=now+std::chrono::seconds(1);
    }
    cache.previous_position=base_position; cache.previous_duration=duration;
    const auto& properties=cache.properties;
	std::string title = winrt::to_string(properties.Title());
	std::string artist = winrt::to_string(properties.Artist());
	std::string album = winrt::to_string(properties.AlbumTitle());
	trim(title);
	trim(artist);
	trim(album);
	if (title.empty()) title = "Unknown track";

    // Metadata can wait seconds. Read a fresh timeline and stamp the same
    // instant used for its wall-clock extrapolation, never the refresh start.
    const auto timeline=session.GetTimelineProperties();
    const auto sample_wall=winrt::clock::now();
    const auto sampled_at=std::chrono::steady_clock::now();
    const double sample_position=static_cast<double>(timeline.Position().count())/1e7;
    const double sample_duration=static_cast<double>(timeline.EndTime().count())/1e7;
	const auto playback = session.GetPlaybackInfo();
	const bool playing =
		playback.PlaybackStatus() == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;

	const auto last_updated = timeline.LastUpdatedTime();
	const int64_t updated_ticks = last_updated.time_since_epoch().count();
	const std::string key = title + "\x1f" + artist + "\x1f" + album;
	const bool track_changed = session_changed || (key != active_key);

	double rate = 1.0;
	if constexpr (requires { playback.PlaybackRate(); })
	{
		if (const auto ref = playback.PlaybackRate())
		{
			const double candidate = ref.Value();
			if (std::isfinite(candidate) && candidate > 0.0)
				rate = std::clamp(candidate, 0.25, 4.0);
		}
	}

	double real_position = sample_position;
	if (playing && updated_ticks > 0)
	{
		const auto now_winrt = sample_wall;
		const int64_t diff = now_winrt.time_since_epoch().count() - updated_ticks;
		if (diff > 0)
		{
			const double elapsed = static_cast<double>(diff) / 1e7;
			real_position = sample_position + elapsed * rate;
		}
	}

	if (sample_duration > 0.0 && real_position > sample_duration) real_position = sample_duration;
	if (real_position < 0.0) real_position = 0.0;

	double effective_rate = rate;
	if (!track_changed && local.active)
	{
		double predicted = local.position;
		if (local.playing)
		{
			const double prev_rate = (std::isfinite(local.playback_rate) && local.playback_rate > 0.0)
				? std::clamp(local.playback_rate, 0.25, 4.0) : 1.0;
			const double since_last = std::chrono::duration<double>(sampled_at - local.sampled_at).count();
			if (since_last > 0.0 && std::isfinite(since_last))
				predicted += (std::min)(since_last, 5.0) * prev_rate;
			if (sample_duration > 0.0) predicted = (std::min)(predicted, sample_duration);
		}

		const bool same_smtc_sample =
			std::abs(sample_position - local.smtc_position) < 1e-4 &&
			updated_ticks == local.smtc_updated_ticks;

		if (playing)
		{
			if (same_smtc_sample && local.playing)
			{
				// SMTC has not pushed a new timeline snapshot since the last poll;
				// stay on steady_clock without wall-clock jitter. If we are slightly
				// ahead of the SMTC clock, keep gently slowing down to reconverge.
				if (updated_ticks > 0 && real_position < predicted)
				{
					const double back_delta = predicted - real_position;
					if (back_delta <= 2.5)
						effective_rate = rate * std::clamp(1.0 - back_delta * 0.35, 0.35, 1.0);
				}
				real_position = predicted;
			}
			else if (real_position < predicted)
			{
				const double back_delta = predicted - real_position;
				// Absorb small SMTC buffer/IPC lag pullbacks (<=2.5s) while still
				// honoring genuine backward seeks immediately.
				if (back_delta <= 2.5)
				{
					real_position = predicted;
					effective_rate = rate * std::clamp(1.0 - back_delta * 0.35, 0.35, 1.0);
				}
			}
		}
		else if (local.playing && real_position < predicted && (predicted - real_position) <= 2.5)
		{
			real_position = predicted;
		}
	}


	local.active = true;
	local.playing = playing;
	local.title = title;
	local.artist = artist;
	local.album = album;
	local.duration = (std::max)(0.0, sample_duration);
	local.position = real_position;
	local.playback_rate = effective_rate;
	local.smtc_position = sample_position;
	local.smtc_updated_ticks = updated_ticks;
	local.sampled_at = sampled_at;

    const auto update_lyrics=[&] {
        refresh_lyrics(local, title, artist, album, local.duration,epoch);
        // A song can change while lyrics are in flight. Verify before publishing
        // the result; a later poll will populate the new track immediately.
        if (!aborted()) {
            auto latest=await_result(session.TryGetMediaPropertiesAsync(),aborted,
                std::chrono::steady_clock::now()+std::chrono::seconds(2));
            if (latest.Title()!=properties.Title() || latest.Artist()!=properties.Artist() || latest.AlbumTitle()!=properties.AlbumTitle()) {
                local.lyrics.clear(); local.active=false; active_key.clear();
                cache.properties=latest; cache.metadata_due={};
                refresh_requested.store(true,std::memory_order_release);
            }
            else if (local.active && local.playing) {
                const auto now_after=std::chrono::steady_clock::now();
                local.extrapolate(now_after);
                local.sampled_at=now_after;
            }
        }
    };
	// Everything below is per-track work: only run it when the song changed.
    if (!lyrics_enabled.load(std::memory_order_relaxed)) { local.lyrics.clear(); local.lyrics_loaded=false; }
    if (!track_changed) {
        if (lyrics_enabled.load(std::memory_order_relaxed) && !local.lyrics_loaded)
            update_lyrics();
        return;
    }
    active_key = key;

	local.lyrics.clear();
	local.lyrics_loaded = false;

	// Album art: read the SMTC thumbnail once per track.
	local.artwork.clear();
	local.artwork_width = 0;
	local.artwork_height = 0;
	try
	{
		const auto reference = properties.Thumbnail();
		if (reference)
		{
			const auto stream = await_result(reference.OpenReadAsync(),aborted,deadline);
			const uint32_t stream_size = static_cast<uint32_t>(stream.Size());
			if (stream_size > 0 && stream_size < 8u * 1024u * 1024u)
			{
				std::vector<unsigned char> encoded(stream_size);
				winrt::Windows::Storage::Streams::DataReader reader(stream);
				await_result(reader.LoadAsync(stream_size),aborted,deadline);
				reader.ReadBytes(winrt::array_view<unsigned char>(encoded));

				int width = 0;
				int height = 0;
				std::vector<unsigned char> pixels;
				if (decode_artwork(encoded, width, height, pixels) && width > 0 && height > 0)
				{
					local.artwork = std::move(pixels);
					local.artwork_width = width;
					local.artwork_height = height;
				}
			}
		}
	}
	catch (...) { }

	// Bump unconditionally: when a cover fails to decode the renderer must
	// still drop the previous track's art instead of keeping it on screen.
	++local.artwork_revision;

	if (lyrics_enabled.load(std::memory_order_relaxed))
	{
		publish(local,epoch); // Show the new cover before the optional network lookup.
        update_lyrics();
	}
}

bool modules::spotify::source::decode_artwork(const std::vector<unsigned char>& encoded,
	int& width, int& height, std::vector<unsigned char>& pixels) const
{
	if (encoded.empty() || encoded.size() > 8u * 1024u * 1024u) return false;

	IWICImagingFactory* factory = nullptr;
	IWICStream* stream = nullptr;
	IWICBitmapDecoder* decoder = nullptr;
	IWICBitmapFrameDecode* frame = nullptr;
	IWICBitmapScaler* scaler = nullptr;
	IWICFormatConverter* converter = nullptr;
	UINT output_width = 0;
	UINT output_height = 0;
	bool success = false;

	if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
		IID_PPV_ARGS(&factory))) || !factory)
		return false;
	if (FAILED(factory->CreateStream(&stream)) || !stream ||
		FAILED(stream->InitializeFromMemory(
			const_cast<BYTE*>(encoded.data()), static_cast<DWORD>(encoded.size()))) ||
		FAILED(factory->CreateDecoderFromStream(stream, nullptr,
			WICDecodeMetadataCacheOnLoad, &decoder)) || !decoder ||
		FAILED(decoder->GetFrame(0, &frame)) || !frame)
		goto cleanup;

	{
		UINT source_width = 0;
		UINT source_height = 0;
		if (FAILED(frame->GetSize(&source_width, &source_height)) ||
			source_width == 0 || source_height == 0)
			goto cleanup;

		// Cap the texture: the HUD draws the art at roughly 96 px, so anything
		// beyond ~320 px is wasted VRAM and upload time.
		const UINT longest = (std::max)(source_width, source_height);
		const double factor = longest > static_cast<UINT>(artwork_max_size)
			? static_cast<double>(artwork_max_size) / static_cast<double>(longest)
			: 1.0;
		output_width = static_cast<UINT>(std::lround(source_width * factor));
		output_height = static_cast<UINT>(std::lround(source_height * factor));
		if (output_width == 0) output_width = 1;
		if (output_height == 0) output_height = 1;
	}

	if (FAILED(factory->CreateBitmapScaler(&scaler)) || !scaler ||
		FAILED(scaler->Initialize(frame, output_width, output_height,
			WICBitmapInterpolationModeHighQualityCubic)) ||
		FAILED(factory->CreateFormatConverter(&converter)) || !converter ||
		FAILED(converter->Initialize(scaler, GUID_WICPixelFormat32bppRGBA,
			WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
		goto cleanup;

	pixels.resize(static_cast<std::size_t>(output_width) * output_height * 4u);
	if (FAILED(converter->CopyPixels(nullptr, output_width * 4u,
		static_cast<UINT>(pixels.size()), pixels.data())))
	{
		pixels.clear();
		goto cleanup;
	}

	width = static_cast<int>(output_width);
	height = static_cast<int>(output_height);
	success = true;

cleanup:
	if (converter) converter->Release();
	if (scaler) scaler->Release();
	if (frame) frame->Release();
	if (decoder) decoder->Release();
	if (stream) stream->Release();
	if (factory) factory->Release();
	if (!success) { pixels.clear(); width = 0; height = 0; }
	return success;
}

void modules::spotify::source::refresh_lyrics(now_playing& local, const std::string& title,
	const std::string& artist, const std::string& album, double duration,std::uint64_t epoch)
{
    const auto aborted=[&] { return cancelled(epoch) || !lyrics_enabled.load(std::memory_order_relaxed); };
    if (aborted()) return;
    // All fallbacks and streaming reads share one overall budget.
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(4);

	const std::string c_title = clean_title(title);
	const std::string c_artist = clean_artist(artist);

	std::vector<lyric_line> parsed;
	std::string document;

	// Cascade 1: Exact get with clean title and clean artist
	std::string path = "/api/get?" + make_track_query(c_title, c_artist, "", "");
	if (http_get("lrclib.net", path, document,aborted,deadline))
	{
		std::size_t search_from = 0;
		if (find_and_parse_synced_lyrics(document, search_from, parsed) && !parsed.empty())
		{
			local.lyrics = std::move(parsed);
			local.lyrics_loaded = true;
			return;
		}
	}

	// Cascade 2: Exact get with raw title and raw artist
	if (c_title != title || c_artist != artist)
	{
		document.clear();
		path = "/api/get?" + make_track_query(title, artist, "", "");
		if (http_get("lrclib.net", path, document,aborted,deadline))
		{
			std::size_t search_from = 0;
			if (find_and_parse_synced_lyrics(document, search_from, parsed) && !parsed.empty())
			{
				local.lyrics = std::move(parsed);
				local.lyrics_loaded = true;
				return;
			}
		}
	}

	// Cascade 3: Search with clean artist and clean title
	document.clear();
	path = "/api/search?q=" + url_encode(c_artist + " " + c_title);
	if (!http_get("lrclib.net", path, document,aborted,deadline))
	{
		// Cascade 4: Search with just clean title
		document.clear();
		path = "/api/search?q=" + url_encode(c_title);
		if (!http_get("lrclib.net", path, document,aborted,deadline))
		{
			local.lyrics.clear();
			local.lyrics_loaded = true;
			return;
		}
	}

	// Scan candidate entries for synced lyrics
	std::size_t search_from = 0;
	while (search_from < document.size())
	{
		parsed.clear();
		const std::size_t prev = search_from;
		if (!find_and_parse_synced_lyrics(document, search_from, parsed)) break;
		if (!parsed.empty())
		{
			local.lyrics = std::move(parsed);
			local.lyrics_loaded = true;
			return;
		}
		if (search_from <= prev) break;
	}

	// Cascade 5: If no synced lyrics, fall back to plain lyrics
	parsed.clear();
	if (parse_plain_lyrics_from_json(document, 0, duration, parsed) && !parsed.empty())
	{
		local.lyrics = std::move(parsed);
		local.lyrics_loaded = true;
		return;
	}

	local.lyrics.clear();
	local.lyrics_loaded = true;
}

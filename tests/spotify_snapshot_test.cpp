#include "../src/modules/visual/spotify_source.hpp"
#include "../src/modules/visual/spotify_palette.hpp"
#include <cassert>
#include <iostream>
#include <limits>

namespace {
    struct counted {
        inline static int alive=0, copies=0;
        counted() { ++alive; }
        counted(const counted&) { ++alive; ++copies; }
        ~counted() { --alive; }
    };
}

int main()
{
    {
        modules::spotify::now_playing sample;
        sample.active=true; sample.playing=true; sample.position=100.; sample.duration=200.;
        sample.sampled_at=std::chrono::steady_clock::time_point{};
        auto a=sample,b=sample,c=sample;
        a.extrapolate(sample.sampled_at+std::chrono::milliseconds(4900));
        b.extrapolate(sample.sampled_at+std::chrono::milliseconds(5100));
        c.extrapolate(sample.sampled_at+std::chrono::seconds(30));
        assert(a.position>104.89 && b.position==105. && c.position==105.);
        sample.position=20.; sample.title="same title"; sample.artist="new artist";
        sample.extrapolate(sample.sampled_at+std::chrono::seconds(1));
        assert(sample.position==21.);
    }
    using namespace modules::spotify;
    now_playing published;
    published.active=true;
    published.artwork=std::vector<unsigned char>(640*640*4,127);
    published.lyrics={{0.,"first"},{2.,"second"},{2.,"same timestamp"},{5.,"last"}};
    const auto* pixels=published.artwork.data();
    const auto* lines=published.lyrics.data();
    // Many frames retain exactly one immutable pixel/lyric allocation.
    for (int frame=0;frame<100000;++frame) {
        auto snapshot=published;
        assert(snapshot.artwork.data()==pixels && snapshot.lyrics.data()==lines);
        snapshot.position=frame/1000.;
        int expected=-1;
        for (std::size_t i=0;i<snapshot.lyrics.size();++i) {
            if (snapshot.lyrics[i].timestamp<=snapshot.position+.05) expected=static_cast<int>(i);
            else break;
        }
        assert(snapshot.current_lyric()==expected);
    }
    auto old=published;
    published.artwork=std::vector<unsigned char>(16,255);
    published.lyrics.clear();
    assert(old.artwork.data()==pixels && old.artwork[0]==127 && old.lyrics.size()==4);
    assert(published.artwork.size()==16 && published.current_lyric()==-1);
    old.position=-1.; assert(old.current_lyric()==-1);
    old.position=2.; assert(old.current_lyric()==2);
    old.position=.25; assert(old.current_lyric()==0); // Backward seek.
    old.position=std::numeric_limits<double>::quiet_NaN(); assert(old.current_lyric()==-1);
    shared_media_buffer<counted> worker, reader;
    for (int track=0;track<10000;++track) {
        worker=std::vector<counted>(4);
        reader=worker;
        assert(counted::alive==4 && counted::copies==0);
        worker.clear(); assert(counted::alive==4);
        reader.clear(); assert(counted::alive==0);
    }

    // Adaptive Spotify palette extraction, readability bounds, deterministic fallback and smooth transitions.
    {
        using namespace modules::spotify_palette;
        auto make_solid = [](unsigned char r, unsigned char g, unsigned char b) {
            std::vector<unsigned char> rgba(32 * 32 * 4);
            for (std::size_t i = 0; i < rgba.size(); i += 4)
            {
                rgba[i + 0] = r; rgba[i + 1] = g; rgba[i + 2] = b; rgba[i + 3] = 255;
            }
            return rgba;
        };

        const auto red_art = make_solid(225, 36, 54);
        const auto blue_art = make_solid(24, 58, 220);
        const auto mono_art = make_solid(180, 180, 180);

        const auto red_pal = derive_from_artwork(red_art.data(), 32, 32, "Song A", "Artist A");
        const auto blue_pal = derive_from_artwork(blue_art.data(), 32, 32, "Song B", "Artist B");
        const auto mono_pal = derive_from_artwork(mono_art.data(), 32, 32, "Song C", "Artist C");

        // Dominant hue preservation + guaranteed dark glass readability and vivid luminous accents.
        assert(red_pal.accent.r > red_pal.accent.b);
        assert(blue_pal.accent.b > blue_pal.accent.r);
        for (const auto& pal : {red_pal, blue_pal, mono_pal, idle_palette()})
        {
            assert(luminance(pal.surface_top) <= 0.18f);
            assert(luminance(pal.surface_bottom) <= 0.10f);
            assert(luminance(pal.accent) >= 0.35f);
            assert(luminance(pal.accent_bright) >= 0.60f);
        }

        // Deterministic stable per-song fallback when artwork is unavailable.
        const auto fb1 = derive_from_track_key("Starboy", "The Weeknd, Daft Punk");
        const auto fb2 = derive_from_track_key("Starboy", "The Weeknd, Daft Punk");
        const auto fb3 = derive_from_track_key("Blinding Lights", "The Weeknd");
        assert(fb1.accent.r == fb2.accent.r && fb1.accent.g == fb2.accent.g && fb1.accent.b == fb2.accent.b);
        assert(fb1.accent.r != fb3.accent.r || fb1.accent.g != fb3.accent.g || fb1.accent.b != fb3.accent.b);
        assert(luminance(fb1.surface_top) <= 0.18f && luminance(fb1.accent) >= 0.35f);

        // Smooth interpolation without flicker or overshoot on track change, and instant snap in reduce_motion.
        animator anim;
        const auto p0 = anim.update(1, 1.f / 60.f, false, false, "Song A", "Artist A", "", red_art.data(), 32, 32, 1);
        assert(std::fabs(p0.accent.r - red_pal.accent.r) < 1e-4f);
        const auto p1 = anim.update(2, 1.f / 60.f, false, false, "Song B", "Artist B", "", blue_art.data(), 32, 32, 2);
        assert(p1.accent.b > p0.accent.b && p1.accent.b < blue_pal.accent.b);
        const auto p1_same_frame = anim.update(2, 1.f / 60.f, false, false, "Song B", "Artist B", "", blue_art.data(), 32, 32, 2);
        assert(p1_same_frame.accent.b == p1.accent.b);
        auto settled = p1;
        for (int f = 3; f <= 180; ++f)
            settled = anim.update(f, 1.f / 60.f, false, false, "Song B", "Artist B", "", blue_art.data(), 32, 32, 2);
        assert(std::fabs(settled.accent.b - blue_pal.accent.b) < 0.01f);
        const auto snapped = anim.update(181, 1.f / 60.f, true, false, "Song A", "Artist A", "", red_art.data(), 32, 32, 3);
        assert(std::fabs(snapped.accent.r - red_pal.accent.r) < 1e-4f);
        anim.reset();
    }

    std::cout << "Spotify: 100000 shared snapshots, seek/timestamp equivalence, 10000 replacements with complete reclamation and adaptive palette passed\n";
}

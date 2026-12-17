// HTTP transport, URL/JSON helpers and LRCLIB synced lyrics parser.
    template<class Cancelled>
    bool http_get(const std::string& host,const std::string& path,std::string& out,
        Cancelled&& cancelled,std::chrono::steady_clock::time_point deadline)
    {
        if (cancelled() || std::chrono::steady_clock::now()>=deadline) return false;
        try {
            using namespace winrt::Windows::Web::Http;
            HttpClient client;
            client.DefaultRequestHeaders().TryAppendWithoutValidation(L"User-Agent",winrt::to_hstring(lyrics_user_agent));
            client.DefaultRequestHeaders().TryAppendWithoutValidation(L"Accept",L"application/json");
            const auto response=await_result(client.GetAsync(
                winrt::Windows::Foundation::Uri(winrt::to_hstring("https://"+host+path)),
                HttpCompletionOption::ResponseHeadersRead),cancelled,deadline);
            if (response.StatusCode()!=HttpStatusCode::Ok) return false;
            const auto stream=await_result(response.Content().ReadAsInputStreamAsync(),cancelled,deadline);
            winrt::Windows::Storage::Streams::DataReader reader(stream);
            reader.InputStreamOptions(winrt::Windows::Storage::Streams::InputStreamOptions::Partial);
            out.clear();
            for (;;) {
                const auto count=await_result(reader.LoadAsync(4096),cancelled,deadline);
                if (!count) break;
                if (out.size()+count>2u*1024u*1024u) return false;
                std::array<unsigned char,4096> bytes{};
                reader.ReadBytes(winrt::array_view<unsigned char>(bytes.data(),bytes.data()+count));
                out.append(reinterpret_cast<const char*>(bytes.data()),count);
            }
            return !cancelled() && !out.empty();
        } catch (...) { return false; }
    }

	// --------------------------------------------------------- JSON (lrclib)

	// Minimal scanner: lrclib only needs "syncedLyrics", an array of
	// [milliseconds, "line"] pairs. Avoids pulling a JSON dependency into the DLL.
	struct json_reader
	{
		const std::string& text;
		std::size_t cursor = 0;

		explicit json_reader(const std::string& source) : text(source) {}

		void skip_space()
		{
			while (cursor < text.size() &&
				(text[cursor] == ' ' || text[cursor] == '\t' ||
					text[cursor] == '\r' || text[cursor] == '\n'))
				++cursor;
		}

		bool consume(char expected)
		{
			skip_space();
			if (cursor >= text.size() || text[cursor] != expected) return false;
			++cursor;
			return true;
		}

		bool peek(char expected)
		{
			skip_space();
			return cursor < text.size() && text[cursor] == expected;
		}

		bool parse_number(double& out)
		{
			skip_space();
			const std::size_t begin = cursor;
			if (cursor < text.size() && (text[cursor] == '-' || text[cursor] == '+')) ++cursor;
			while (cursor < text.size() &&
				((text[cursor] >= '0' && text[cursor] <= '9') || text[cursor] == '.' ||
					text[cursor] == 'e' || text[cursor] == 'E' || text[cursor] == '-' ||
					text[cursor] == '+'))
				++cursor;
			if (cursor == begin) return false;
			out = std::strtod(text.substr(begin, cursor - begin).c_str(), nullptr);
			return true;
		}

		static void append_utf8(std::string& out, unsigned int codepoint)
		{
			if (codepoint <= 0x7F) out.push_back(static_cast<char>(codepoint));
			else if (codepoint <= 0x7FF)
			{
				out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
				out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
			}
			else if (codepoint <= 0xFFFF)
			{
				out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
				out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
				out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
			}
			else
			{
				out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
				out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
				out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
				out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
			}
		}

		bool parse_hex4(unsigned int& out)
		{
			if (cursor + 4 > text.size()) return false;
			unsigned int value = 0;
			for (int index = 0; index < 4; ++index)
			{
				const char character = text[cursor++];
				value <<= 4;
				if (character >= '0' && character <= '9') value |= static_cast<unsigned>(character - '0');
				else if (character >= 'a' && character <= 'f') value |= static_cast<unsigned>(character - 'a' + 10);
				else if (character >= 'A' && character <= 'F') value |= static_cast<unsigned>(character - 'A' + 10);
				else return false;
			}
			out = value;
			return true;
		}

		bool parse_string(std::string& out)
		{
			if (!consume('"')) return false;
			out.clear();
			while (cursor < text.size())
			{
				const char character = text[cursor++];
				if (character == '"') return true;
				if (character != '\\') { out.push_back(character); continue; }
				if (cursor >= text.size()) return false;
				const char escape = text[cursor++];
				switch (escape)
				{
				case '"': out.push_back('"'); break;
				case '\\': out.push_back('\\'); break;
				case '/': out.push_back('/'); break;
				case 'b': out.push_back('\b'); break;
				case 'f': out.push_back('\f'); break;
				case 'n': out.push_back('\n'); break;
				case 'r': out.push_back('\r'); break;
				case 't': out.push_back('\t'); break;
				case 'u':
				{
					unsigned int codepoint = 0;
					if (!parse_hex4(codepoint)) return false;
					if (codepoint >= 0xD800 && codepoint <= 0xDBFF &&
						cursor + 1 < text.size() && text[cursor] == '\\' && text[cursor + 1] == 'u')
					{
						cursor += 2;
						unsigned int low = 0;
						if (parse_hex4(low))
							codepoint = 0x10000u + ((codepoint - 0xD800u) << 10) + (low - 0xDC00u);
					}
					append_utf8(out, codepoint);
					break;
				}
				default: out.push_back(escape); break;
				}
			}
			return false;
		}
	};

	std::string clean_title(std::string_view raw)
	{
		std::string s(raw);
		trim(s);

		// Look for dash-separated suffixes like " - 2020 Remaster", " - feat. ...", " - Radio Edit"
		const std::size_t pos_dash = s.find(" - ");
		if (pos_dash != std::string::npos)
		{
			std::string suffix = s.substr(pos_dash + 3);
			std::string lower = suffix;
			std::transform(lower.begin(), lower.end(), lower.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (lower.find("remaster") != std::string::npos ||
				lower.find("feat") != std::string::npos ||
				lower.find("ft.") != std::string::npos ||
				lower.find("edit") != std::string::npos ||
				lower.find("version") != std::string::npos ||
				lower.find("mix") != std::string::npos ||
				lower.find("live") != std::string::npos ||
				lower.find("deluxe") != std::string::npos ||
				lower.find("bonus") != std::string::npos ||
				lower.find("acoustic") != std::string::npos ||
				lower.find("anniversary") != std::string::npos ||
				lower.find("original") != std::string::npos ||
				lower.find("mono") != std::string::npos ||
				lower.find("stereo") != std::string::npos ||
				lower.find("instrumental") != std::string::npos)
			{
				s = s.substr(0, pos_dash);
				trim(s);
			}
		}

		// Strip parentheses or brackets containing secondary tags like (feat. ...), [Remastered]
		auto strip_tags = [&](char open_ch, char close_ch)
		{
			std::size_t open_pos = s.find(open_ch);
			while (open_pos != std::string::npos)
			{
				const std::size_t close_pos = s.find(close_ch, open_pos + 1);
				if (close_pos == std::string::npos) break;
				std::string inside = s.substr(open_pos + 1, close_pos - open_pos - 1);
				std::string lower = inside;
				std::transform(lower.begin(), lower.end(), lower.begin(),
					[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				if (lower.find("feat") != std::string::npos ||
					lower.find("ft.") != std::string::npos ||
					lower.find("with") != std::string::npos ||
					lower.find("remaster") != std::string::npos ||
					lower.find("deluxe") != std::string::npos ||
					lower.find("version") != std::string::npos ||
					lower.find("edit") != std::string::npos ||
					lower.find("bonus") != std::string::npos ||
					lower.find("live") != std::string::npos ||
					lower.find("acoustic") != std::string::npos ||
					lower.find("official") != std::string::npos ||
					lower.find("video") != std::string::npos)
				{
					s.erase(open_pos, close_pos - open_pos + 1);
					trim(s);
					open_pos = s.find(open_ch);
				}
				else
				{
					open_pos = s.find(open_ch, close_pos + 1);
				}
			}
		};

		strip_tags('(', ')');
		strip_tags('[', ']');
		trim(s);
		return s.empty() ? std::string(raw) : s;
	}

	std::string clean_artist(std::string_view raw)
	{
		std::string s(raw);
		trim(s);
		const std::size_t cut = s.find_first_of(",;/");
		if (cut != std::string::npos)
		{
			s = s.substr(0, cut);
			trim(s);
		}
		std::string lower = s;
		std::transform(lower.begin(), lower.end(), lower.begin(),
			[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		const std::size_t feat_pos = lower.find(" feat");
		if (feat_pos != std::string::npos)
		{
			s = s.substr(0, feat_pos);
			trim(s);
		}
		const std::size_t ft_pos = lower.find(" ft");
		if (ft_pos != std::string::npos)
		{
			s = s.substr(0, ft_pos);
			trim(s);
		}
		return s.empty() ? std::string(raw) : s;
	}

	// LRC timestamps are "[mm:ss.xx]" or "[hh:mm:ss.xx]".
	bool parse_lrc_timestamp(std::string_view tag, double& out)
	{
		if (tag.empty()) return false;
		if (tag.front() == '[') tag.remove_prefix(1);
		if (!tag.empty() && tag.back() == ']') tag.remove_suffix(1);
		if (tag.empty()) return false;

		// Metadata lines like "ar:Artist" or "ti:Title" start with letters, not digits
		if (!std::isdigit(static_cast<unsigned char>(tag.front()))) return false;

		std::vector<std::string_view> parts;
		std::size_t start = 0;
		while (start < tag.size())
		{
			const std::size_t colon = tag.find(':', start);
			if (colon == std::string_view::npos)
			{
				parts.push_back(tag.substr(start));
				break;
			}
			parts.push_back(tag.substr(start, colon - start));
			start = colon + 1;
		}

		if (parts.size() < 2 || parts.size() > 3) return false;

		auto parse_num = [](std::string_view sv, double& val) -> bool
		{
			if (sv.empty()) return false;
			std::string str(sv);
			for (char& ch : str) { if (ch == ',') ch = '.'; }
			char* end_ptr = nullptr;
			val = std::strtod(str.c_str(), &end_ptr);
			return end_ptr != str.c_str();
		};

		double hours = 0.0;
		double minutes = 0.0;
		double seconds = 0.0;

		if (parts.size() == 2)
		{
			// mm:ss or mm:ss.xx
			if (!parse_num(parts[0], minutes)) return false;
			if (!parse_num(parts[1], seconds)) return false;
		}
		else if (parts.size() == 3)
		{
			// hh:mm:ss or hh:mm:ss.xx
			if (!parse_num(parts[0], hours)) return false;
			if (!parse_num(parts[1], minutes)) return false;
			if (!parse_num(parts[2], seconds)) return false;
		}

		out = hours * 3600.0 + minutes * 60.0 + seconds;
		return true;
	}

	// lrclib ships synced lyrics as a raw LRC block inside a JSON string.
	bool parse_lrc_block(const std::string& block, std::vector<modules::spotify::lyric_line>& out)
	{
		std::vector<modules::spotify::lyric_line> parsed;
		std::size_t cursor = 0;
		while (cursor < block.size())
		{
			std::size_t line_end = block.find('\n', cursor);
			if (line_end == std::string::npos) line_end = block.size();
			std::string_view raw(block.data() + cursor, line_end - cursor);
			cursor = line_end + 1;

			// A line may carry several timestamps, e.g. "[00:12.00][01:30.00] chorus".
			std::vector<double> stamps;
			std::size_t offset = 0;
			while (offset < raw.size() && raw[offset] == '[')
			{
				const std::size_t close = raw.find(']', offset + 1);
				if (close == std::string_view::npos) break;
				double timestamp = 0.0;
				if (parse_lrc_timestamp(raw.substr(offset + 1, close - offset - 1), timestamp))
					stamps.push_back(timestamp);
				offset = close + 1;
			}
			if (stamps.empty()) continue; // metadata tags such as [ar:Artist]

			std::string text(raw.substr(offset));
			trim(text);
			if (text.empty()) continue;
			for (const double timestamp : stamps)
				parsed.push_back({ timestamp, text });
		}

		if (parsed.empty()) return false;

		std::stable_sort(parsed.begin(), parsed.end(),
			[](const modules::spotify::lyric_line& a, const modules::spotify::lyric_line& b)
			{
				return a.timestamp < b.timestamp;
			});

		out = std::move(parsed);
		return true;
	}

	bool parse_plain_lyrics(const std::string& block, double duration,
		std::vector<modules::spotify::lyric_line>& out)
	{
		std::vector<std::string> lines;
		std::size_t cursor = 0;
		while (cursor < block.size())
		{
			std::size_t line_end = block.find('\n', cursor);
			if (line_end == std::string::npos) line_end = block.size();
			std::string line(block.data() + cursor, line_end - cursor);
			cursor = line_end + 1;
			trim(line);
			if (!line.empty()) lines.push_back(std::move(line));
		}
		if (lines.empty()) return false;

		out.clear();
		out.reserve(lines.size());
		const double song_dur = duration > 10.0 ? duration : (static_cast<double>(lines.size()) * 4.0);
		const double step = song_dur / static_cast<double>(lines.size() + 1);
		for (std::size_t i = 0; i < lines.size(); ++i)
		{
			out.push_back({ static_cast<double>(i) * step, std::move(lines[i]) });
		}
		return !out.empty();
	}

	// Older lrclib responses encoded the same data as [[ms, "line"], ...].
	bool parse_synced_array(json_reader& reader, std::vector<modules::spotify::lyric_line>& out)
	{
		std::vector<modules::spotify::lyric_line> parsed;
		while (!reader.consume(']'))
		{
			if (!reader.consume('[')) return false;
			double timestamp = 0.0;
			reader.parse_number(timestamp);
			if (!reader.consume(',')) return false;
			std::string line;
			if (!reader.parse_string(line)) return false;
			if (!reader.consume(']')) return false;

			modules::spotify::lyric_line entry;
			entry.timestamp = timestamp / 1000.0;
			entry.text = std::move(line);
			trim(entry.text);
			if (!entry.text.empty()) parsed.push_back(std::move(entry));

			if (reader.consume(',')) continue;
			if (!reader.consume(']')) return false;
		}

		if (parsed.empty()) return false;
		out = std::move(parsed);
		return true;
	}

	bool find_and_parse_synced_lyrics(const std::string& document, std::size_t& search_from,
		std::vector<modules::spotify::lyric_line>& out)
	{
		const std::string key = "\"syncedLyrics\"";
		const std::size_t key_position = document.find(key, search_from);
		if (key_position == std::string::npos) return false;

		json_reader reader(document);
		reader.cursor = key_position + key.size();
		search_from = reader.cursor;
		if (!reader.consume(':')) return true;

		std::vector<modules::spotify::lyric_line> parsed;
		if (reader.peek('"'))
		{
			std::string block;
			if (reader.parse_string(block))
			{
				parse_lrc_block(block, parsed);
			}
		}
		else if (reader.consume('['))
		{
			parse_synced_array(reader, parsed);
		}

		search_from = reader.cursor;
		if (!parsed.empty())
		{
			out = std::move(parsed);
		}
		return true;
	}

	bool parse_plain_lyrics_from_json(const std::string& document, std::size_t search_from,
		double duration, std::vector<modules::spotify::lyric_line>& out)
	{
		const std::string key = "\"plainLyrics\"";
		const std::size_t key_position = document.find(key, search_from);
		if (key_position == std::string::npos) return false;

		json_reader reader(document);
		reader.cursor = key_position + key.size();
		if (!reader.consume(':')) return false;

		if (reader.peek('"'))
		{
			std::string block;
			if (reader.parse_string(block))
			{
				return parse_plain_lyrics(block, duration, out);
			}
		}
		return false;
	}

	std::string make_track_query(const std::string& title, const std::string& artist,
		const std::string& album, const char* prefix)
	{
		std::string query = prefix;
		query += "track_name=" + url_encode(title);
		if (!artist.empty()) query += "&artist_name=" + url_encode(artist);
		if (!album.empty()) query += "&album_name=" + url_encode(album);
		return query;
	}

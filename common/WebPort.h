#pragma once

// Fallout 4 Online: a small web port beside the dedicated server (TCP; the game itself uses UDP).
//
//   GET  /status       the server's status file (--status-file), as JSON, readable from any web page (CORS *).
//   POST /crash        a crash or bug report the launcher sends after a crash (text, at most MAX_REPORT bytes), kept in
//                      the reports folder for the server's owner. Each address may send MAX_PER_HOUR an hour, and the
//                      folder holds at most MAX_FILES (then new ones are turned away; nothing is ever deleted here).
//
// One connection at a time on its own thread, each with a short time limit, so a slow or silent client holds it
// up for seconds at most. Never anything else: no files are served, no paths are read from a request.

#include <atomic>
#include <charconv>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>

namespace WebPort
{
	inline constexpr std::size_t MAX_REPORT = 1024 * 1024;
	inline constexpr std::size_t MAX_HEADER = 8192;
	inline constexpr int         MAX_PER_HOUR = 10;
	inline constexpr std::size_t MAX_FILES = 500;

	// What a request asks (Parse): pure, so the tests can drive it without a socket.
	struct Request
	{
		enum class Kind : std::uint8_t
		{
			kIncomplete,  // the header isn't all here yet
			kBad,         // not a request this port answers (400/404/405/413)
			kStatus,
			kCrash,
			kOptions,  // a browser's CORS preflight
		};
		Kind        kind = Kind::kIncomplete;
		int         error = 0;          // for kBad: the HTTP status to answer
		std::size_t bodyStart = 0;      // where the body starts in the bytes read
		std::size_t contentLength = 0;  // kCrash
	};

	[[nodiscard]] inline std::string Lower(std::string_view a_text)
	{
		std::string out{ a_text };
		for (auto& c : out) {
			if (c >= 'A' && c <= 'Z') {
				c = static_cast<char>(c - 'A' + 'a');
			}
		}
		return out;
	}

	[[nodiscard]] inline Request Parse(std::string_view a_bytes)
	{
		using Kind = Request::Kind;
		const auto end = a_bytes.find("\r\n\r\n");
		if (end == std::string_view::npos) {
			return a_bytes.size() > MAX_HEADER ? Request{ Kind::kBad, 431 } : Request{};
		}
		const auto header = a_bytes.substr(0, end);
		const auto lineEnd = header.find("\r\n");
		const auto first = header.substr(0, lineEnd);
		const auto space1 = first.find(' ');
		const auto space2 = space1 == std::string_view::npos ? std::string_view::npos : first.find(' ', space1 + 1);
		if (space2 == std::string_view::npos) {
			return { Kind::kBad, 400 };
		}
		const auto method = first.substr(0, space1);
		auto       path = first.substr(space1 + 1, space2 - space1 - 1);
		if (const auto query = path.find('?'); query != std::string_view::npos) {
			path = path.substr(0, query);
		}
		Request out;
		out.bodyStart = end + 4;
		if (method == "OPTIONS") {
			out.kind = Kind::kOptions;
			return out;
		}
		if (path == "/status" || path == "/status.json") {
			if (method != "GET" && method != "HEAD") {
				return { Kind::kBad, 405 };
			}
			out.kind = Kind::kStatus;
			return out;
		}
		if (path != "/crash") {
			return { Kind::kBad, 404 };
		}
		if (method != "POST") {
			return { Kind::kBad, 405 };
		}
		// Content-Length, required.
		bool              found = false;
		std::size_t       at = lineEnd == std::string_view::npos ? header.size() : lineEnd + 2;
		while (at < header.size()) {
			auto next = header.find("\r\n", at);
			if (next == std::string_view::npos) {
				next = header.size();
			}
			const auto line = header.substr(at, next - at);
			const auto colon = line.find(':');
			if (colon != std::string_view::npos && Lower(line.substr(0, colon)) == "content-length") {
				auto value = line.substr(colon + 1);
				while (!value.empty() && value.front() == ' ') {
					value.remove_prefix(1);
				}
				std::size_t length = 0;
				const auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), length);
				if (ec != std::errc{} || ptr != value.data() + value.size()) {
					return { Kind::kBad, 400 };
				}
				out.contentLength = length;
				found = true;
			}
			at = next + 2;
		}
		if (!found || out.contentLength == 0) {
			return { Kind::kBad, 411 };
		}
		if (out.contentLength > MAX_REPORT) {
			return { Kind::kBad, 413 };
		}
		out.kind = Kind::kCrash;
		return out;
	}

	// A report's text made safe to keep: printable ASCII, tabs and line breaks only (anything else becomes '?').
	[[nodiscard]] inline std::string CleanReport(std::string_view a_body)
	{
		std::string out;
		out.reserve(a_body.size());
		for (const char c : a_body) {
			const auto u = static_cast<unsigned char>(c);
			out.push_back((u >= 0x20 && u < 0x7F) || c == '\t' || c == '\n' || c == '\r' ? c : '?');
		}
		return out;
	}

	class Server
	{
	public:
		using LogFn = std::function<void(std::string_view)>;

		// a_statusFile: the file GET /status answers with. a_reportsDir: where POST /crash files go (made if missing).
		Server(LogFn a_log, std::string a_statusFile, std::string a_reportsDir);
		~Server();

		Server(const Server&) = delete;
		Server& operator=(const Server&) = delete;

		// Listens on a_port (TCP, every address of this machine). False if it can't (the reason logged).
		bool Start(std::uint16_t a_port);
		void Stop();

	private:
		void Run();
		void Serve(std::intptr_t a_socket, std::uint32_t a_address);
		bool MayReport(std::uint32_t a_address);

		LogFn                                     log;
		std::string                               statusFile;
		std::string                               reportsDir;
		std::intptr_t                             listener = -1;
		std::thread                               thread;
		std::atomic<bool>                         stopping{ false };
		std::unordered_map<std::uint32_t, std::pair<std::int64_t, int>> reportsByAddress;  // address: hour, count
		std::uint32_t                             saved = 0;
	};
}

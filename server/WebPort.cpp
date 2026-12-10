// Fallout 4 Online: the dedicated server's web port (common/WebPort.h): the status file and crash reports over TCP.

#include "WebPort.h"

#ifdef _WIN32
#	ifndef WIN32_LEAN_AND_MEAN
#		define WIN32_LEAN_AND_MEAN
#	endif
#	ifndef NOMINMAX
#		define NOMINMAX
#	endif
#	include <winsock2.h>
#	include <ws2tcpip.h>
#	pragma comment(lib, "ws2_32.lib")
using SocketLength = int;
#else
#	include <arpa/inet.h>
#	include <netinet/in.h>
#	include <poll.h>
#	include <sys/socket.h>
#	include <sys/time.h>
#	include <unistd.h>
using SocketLength = socklen_t;
#endif

#include <chrono>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>

namespace WebPort
{
	namespace
	{
#ifdef _WIN32
		using Socket = SOCKET;
		constexpr Socket BAD = INVALID_SOCKET;
		void Close(Socket a_socket) { closesocket(a_socket); }
#else
		using Socket = int;
		constexpr Socket BAD = -1;
		void Close(Socket a_socket) { close(a_socket); }
#endif

		void SetTimeout(Socket a_socket, int a_seconds)
		{
#ifdef _WIN32
			const DWORD ms = static_cast<DWORD>(a_seconds) * 1000;
			setsockopt(a_socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
			setsockopt(a_socket, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
#else
			timeval tv{ a_seconds, 0 };
			setsockopt(a_socket, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
			setsockopt(a_socket, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
		}

		void SendAll(Socket a_socket, std::string_view a_data)
		{
			while (!a_data.empty()) {
				const auto sent = send(a_socket, a_data.data(), static_cast<int>((std::min<std::size_t>)(a_data.size(), 65536)), 0);
				if (sent <= 0) {
					return;
				}
				a_data.remove_prefix(static_cast<std::size_t>(sent));
			}
		}

		std::string_view Reason(int a_code)
		{
			switch (a_code) {
			case 200:
				return "OK";
			case 204:
				return "No Content";
			case 400:
				return "Bad Request";
			case 404:
				return "Not Found";
			case 405:
				return "Method Not Allowed";
			case 411:
				return "Length Required";
			case 413:
				return "Payload Too Large";
			case 429:
				return "Too Many Requests";
			case 431:
				return "Request Header Fields Too Large";
			case 503:
				return "Service Unavailable";
			default:
				return "Error";
			}
		}

		void Answer(Socket a_socket, int a_code, std::string_view a_type, std::string_view a_body, bool a_head = false)
		{
			SendAll(a_socket, std::format("HTTP/1.1 {} {}\r\nContent-Type: {}\r\nContent-Length: {}\r\nAccess-Control-Allow-Origin: *\r\n"
										  "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\nAccess-Control-Allow-Headers: Content-Type\r\nCache-Control: no-store\r\n"
										  "Connection: close\r\n\r\n",
								  a_code, Reason(a_code), a_type, a_body.size()));
			if (!a_head) {
				SendAll(a_socket, a_body);
			}
		}
	}

	Server::Server(LogFn a_log, std::string a_statusFile, std::string a_reportsDir) :
		log(std::move(a_log)), statusFile(std::move(a_statusFile)), reportsDir(std::move(a_reportsDir))
	{}

	Server::~Server()
	{
		Stop();
	}

	bool Server::Start(std::uint16_t a_port)
	{
#ifdef _WIN32
		WSADATA data;
		WSAStartup(MAKEWORD(2, 2), &data);
#endif
		const Socket s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		if (s == BAD) {
			log("web: could not make a socket");
			return false;
		}
		int yes = 1;
		setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
		sockaddr_in address{};
		address.sin_family = AF_INET;
		address.sin_addr.s_addr = htonl(INADDR_ANY);
		address.sin_port = htons(a_port);
		if (bind(s, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0 || listen(s, 16) != 0) {
			Close(s);
			log(std::format("web: could not listen on TCP port {} (in use?)", a_port));
			return false;
		}
		listener = static_cast<std::intptr_t>(s);
		stopping = false;
		thread = std::thread{ [this] { Run(); } };
		log(std::format("web: status and crash reports on TCP port {}", a_port));
		return true;
	}

	void Server::Stop()
	{
		if (listener == -1) {
			return;
		}
		stopping = true;
		Close(static_cast<Socket>(listener));
		if (thread.joinable()) {
			thread.join();
		}
		listener = -1;
	}

	void Server::Run()
	{
		while (!stopping) {
			sockaddr_in  from{};
			SocketLength length = sizeof(from);
			const Socket client = accept(static_cast<Socket>(listener), reinterpret_cast<sockaddr*>(&from), &length);
			if (client == BAD) {
				if (stopping) {
					return;
				}
				std::this_thread::sleep_for(std::chrono::milliseconds(100));
				continue;
			}
			SetTimeout(client, 5);
			Serve(static_cast<std::intptr_t>(client), ntohl(from.sin_addr.s_addr));
			Close(client);
		}
	}

	bool Server::MayReport(std::uint32_t a_address)
	{
		const auto hour = std::chrono::duration_cast<std::chrono::hours>(std::chrono::steady_clock::now().time_since_epoch()).count();
		if (reportsByAddress.size() > 10000) {
			reportsByAddress.clear();
		}
		auto& [when, count] = reportsByAddress[a_address];
		if (when != hour) {
			when = hour;
			count = 0;
		}
		return ++count <= MAX_PER_HOUR;
	}

	void Server::Serve(std::intptr_t a_socket, std::uint32_t a_address)
	{
		const auto  s = static_cast<Socket>(a_socket);
		const auto  deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
		std::string bytes;
		Request     request;
		char        buffer[16384];
		for (;;) {
			request = Parse(bytes);
			if (request.kind != Request::Kind::kIncomplete && (request.kind != Request::Kind::kCrash || bytes.size() >= request.bodyStart + request.contentLength)) {
				break;
			}
			if (std::chrono::steady_clock::now() > deadline) {
				return;
			}
			const auto got = recv(s, buffer, sizeof(buffer), 0);
			if (got <= 0) {
				return;  // closed, or silent past the time limit
			}
			bytes.append(buffer, static_cast<std::size_t>(got));
		}
		switch (request.kind) {
		case Request::Kind::kOptions:
			Answer(s, 204, "text/plain", "");
			return;
		case Request::Kind::kBad:
			Answer(s, request.error, "text/plain", "no\n");
			return;
		case Request::Kind::kStatus:
			{
				std::ifstream      in(statusFile, std::ios::binary);
				std::ostringstream text;
				if (in) {
					text << in.rdbuf();
				}
				if (text.str().empty()) {
					Answer(s, 503, "application/json", "{ \"online\": false }\n");
				} else {
					Answer(s, 200, "application/json; charset=utf-8", text.str(), bytes.starts_with("HEAD"));
				}
				return;
			}
		case Request::Kind::kCrash:
			{
				if (!MayReport(a_address)) {
					Answer(s, 429, "text/plain", "too many reports from here this hour\n");
					return;
				}
				std::error_code ec;
				std::filesystem::create_directories(reportsDir, ec);
				std::size_t files = 0;
				for (const auto& entry : std::filesystem::directory_iterator(reportsDir, ec)) {
					files += entry.is_regular_file() ? 1 : 0;
				}
				if (files >= MAX_FILES) {
					Answer(s, 503, "text/plain", "the server's report folder is full\n");
					return;
				}
				const auto        now = std::time(nullptr);
				std::tm           local{};
#ifdef _WIN32
				localtime_s(&local, &now);
#else
				localtime_r(&now, &local);
#endif
				char stamp[32];
				std::strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H-%M-%S", &local);
				const auto name = std::format("report-{}-{}.txt", stamp, ++saved);
				std::ofstream out(std::filesystem::path{ reportsDir } / name, std::ios::binary);
				out << CleanReport(std::string_view{ bytes }.substr(request.bodyStart, request.contentLength));
				if (!out.flush()) {
					Answer(s, 503, "text/plain", "could not save it\n");
					return;
				}
				log(std::format("web: crash report saved as {}", name));  // never the sender's address: the log is shared
				Answer(s, 200, "text/plain", "thanks\n");
				return;
			}
		default:
			return;
		}
	}
}

// SPDX-License-Identifier: GPL-3.0-only
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include <obs-module.h>
#include "overlays.h"
#include <util/platform.h>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
}
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include <memory>

namespace {
#ifdef _WIN32
using PollFd = WSAPOLLFD;
constexpr short kPollRead = POLLRDNORM, kPollWrite = POLLWRNORM;
inline int poll_socket(PollFd *fds, int count, int ms) { return WSAPoll(fds, count, ms); }
inline bool net_start() { WSADATA data{}; return WSAStartup(MAKEWORD(2, 2), &data) == 0; }
inline void net_stop() { WSACleanup(); }
inline bool set_nonblocking(SOCKET s) { u_long mode = 1; return ioctlsocket(s, FIONBIO, &mode) == 0; }
inline void close_socket(SOCKET s) { closesocket(s); }
inline bool connect_in_progress() { return WSAGetLastError() == WSAEWOULDBLOCK; }
inline bool recv_would_block() { return WSAGetLastError() == WSAEWOULDBLOCK; }
inline bool parse_ipv4(const char *text, in_addr *out) { return InetPtonA(AF_INET, text, out) == 1; }
#else
using SOCKET = int;
constexpr SOCKET INVALID_SOCKET = -1;
using PollFd = pollfd;
constexpr short kPollRead = POLLIN, kPollWrite = POLLOUT;
inline int poll_socket(PollFd *fds, int count, int ms) { return poll(fds, count, ms); }
inline bool net_start() { return true; }
inline void net_stop() {}
inline bool set_nonblocking(SOCKET s)
{
	const int flags = fcntl(s, F_GETFL, 0);
	return flags >= 0 && fcntl(s, F_SETFL, flags | O_NONBLOCK) == 0;
}
inline void close_socket(SOCKET s) { close(s); }
inline bool connect_in_progress() { return errno == EINPROGRESS; }
inline bool recv_would_block() { return errno == EWOULDBLOCK || errno == EAGAIN || errno == EINTR; }
inline bool parse_ipv4(const char *text, in_addr *out) { return inet_pton(AF_INET, text, out) == 1; }
#endif

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
struct Decoder {
	AVCodecParserContext *parser = nullptr;
	AVCodecContext *codec = nullptr;
	AVFrame *frame = av_frame_alloc();
	AVFrame *latest = av_frame_alloc();
	SwsContext *scale = nullptr;
	AVColorSpace color_space = AVCOL_SPC_UNSPECIFIED;
	AVColorRange color_range = AVCOL_RANGE_UNSPECIFIED;
	std::vector<uint8_t> pixels;
	int width = 0, height = 0, pixel_format = AV_PIX_FMT_NONE;
	Decoder() = default;
	Decoder(const Decoder &) = delete;
	Decoder &operator=(const Decoder &) = delete;
	~Decoder()
	{
		if (parser) av_parser_close(parser);
		avcodec_free_context(&codec);
		av_frame_free(&frame);
		av_frame_free(&latest);
		sws_freeContext(scale);
	}
	bool open(AVCodecID id)
	{
		const auto *implementation = avcodec_find_decoder(id);
		if (!implementation || !frame || !latest) return false;
		parser = av_parser_init(id);
		codec = avcodec_alloc_context3(implementation);
		if (!parser || !codec) return false;
		// Armed HEVC can reach 100 fps. Frame threading keeps decoding ahead
		// of the TCP stream, even when parallel slice decoding is unavailable.
		codec->thread_count = id == AV_CODEC_ID_HEVC ? 4 : 1;
		codec->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
		if (id == AV_CODEC_ID_HEVC)
			codec->err_recognition |= AV_EF_IGNORE_ERR;
		codec->max_pixels = 4096 * 2160;
		codec->flags |= AV_CODEC_FLAG_OUTPUT_CORRUPT;
		return avcodec_open2(codec, implementation, nullptr) == 0;
	}
	bool convert()
	{
		if (latest->width <= 0 || latest->height <= 0 ||
		    latest->width > 4096 || latest->height > 2160) return false;
		SwsContext *const previous = scale;
		scale = sws_getCachedContext(scale, latest->width, latest->height,
			static_cast<AVPixelFormat>(latest->format), latest->width, latest->height,
			AV_PIX_FMT_BGRA, SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);
		if (!scale) return false;
		// swscale assumes BT.601 unless told otherwise. The goggles send BT.709.
		if (scale != previous || width != latest->width || height != latest->height ||
		    pixel_format != latest->format || color_space != latest->colorspace || color_range != latest->color_range) {
			pixel_format = latest->format;
			color_space = latest->colorspace;
			color_range = latest->color_range;
			const int matrix = color_space == AVCOL_SPC_UNSPECIFIED ? SWS_CS_ITU709 : color_space;
			sws_setColorspaceDetails(scale, sws_getCoefficients(matrix), color_range == AVCOL_RANGE_JPEG,
				sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);
		}
		width = latest->width;
		height = latest->height;
		const int stride = width * 4;
		pixels.resize(static_cast<size_t>(stride) * latest->height);
		uint8_t *output[] = {pixels.data(), nullptr, nullptr, nullptr};
		int strides[] = {stride, 0, 0, 0};
		return sws_scale(scale, latest->data, latest->linesize, 0, latest->height,
			output, strides) == latest->height;
	}
};

// Finds the first parameter set that identifies the codec. These header bytes
// are not used by the other codec, and a start code cannot occur inside a NAL.
AVCodecID find_codec(const uint8_t *data, size_t size, size_t &start)
{
	for (start = 0; start + 5 <= size; ++start) {
		if (data[start] || data[start + 1] || data[start + 2] != 1) continue;
		const uint8_t header = data[start + 3];
		if (header == 0x67 || header == 0x47 || header == 0x27) return AV_CODEC_ID_H264;
		if ((header == 0x40 || header == 0x42) && data[start + 4] == 1) return AV_CODEC_ID_HEVC;
	}
	return AV_CODEC_ID_NONE;
}

constexpr const char *overlay_keys[][6] = {
	{"stats", "stats_x", "stats_y", "stats_corner", "stats_scale", "stats_background"},
	{"graph", "graph_x", "graph_y", "graph_corner", "graph_scale", "graph_background"},
	{"status", "status_x", "status_y", "status_corner", "status_scale", "status_background"},
};
constexpr const char *overlay_labels[] = {"Bitrate and FPS", "Frame time graph", "Connection status"};

struct Source {
	obs_source_t *obs;
	std::mutex mutex;
	std::string host;
	int port = 9100;
	unsigned revision = 0;
	OverlaySettings overlays;
	int width = 640, height = 360;
	std::vector<uint8_t> blank;
	std::jthread worker;

	OverlaySettings get_overlays()
	{
		std::scoped_lock lock(mutex);
		return overlays;
	}

	void publish(uint8_t *pixels)
	{
		obs_source_frame output{};
		output.data[0] = pixels;
		output.linesize[0] = width * 4;
		output.width = width;
		output.height = height;
		output.format = VIDEO_FORMAT_BGRA;
		output.timestamp = os_gettime_ns();
		obs_source_output_video(obs, &output);
	}

	void show_empty(OverlayPainter &painter, bool connected)
	{
		auto settings = get_overlays();
		if (!settings[2].enabled) {
			obs_source_output_video(obs, nullptr);
			return;
		}
		settings[0].enabled = settings[1].enabled = false;
		blank.assign(static_cast<size_t>(width) * height * 4, 0);
		painter.draw(blank.data(), width, height, settings, connected, 0, 0, {});
		publish(blank.data());
	}

	explicit Source(obs_source_t *source) : obs(source) {}
	void update(obs_data_t *settings)
	{
		std::scoped_lock lock(mutex);
		const std::string new_host = obs_data_get_string(settings, "host");
		const int new_port = static_cast<int>(obs_data_get_int(settings, "port"));
		if (host != new_host || port != new_port) {
			host = new_host;
			port = new_port;
			++revision;
		}
		for (int i = 0; i < 3; ++i) {
			const auto read_position = [&](int index, long long min, long long max) {
				return static_cast<int>(std::clamp(obs_data_get_int(settings, overlay_keys[i][index]), min, max));
			};
			overlays[i] = {obs_data_get_bool(settings, overlay_keys[i][0]),
				read_position(1, 0, 1920), read_position(2, 0, 1080),
				read_position(3, 0, 3), read_position(4, 25, 300), obs_data_get_bool(settings, overlay_keys[i][5])};
		}
	}
	void run(std::stop_token stop)
	{
		if (!net_start()) return;
		OverlayPainter painter;
		while (!stop.stop_requested()) {
			show_empty(painter, false);
			std::string address;
			int service;
			unsigned current;
			{
				std::scoped_lock lock(mutex);
				address = host;
				service = port;
				current = revision;
			}
			auto active = [&] {
				std::scoped_lock lock(mutex);
				return !stop.stop_requested() && current == revision;
			};
			sockaddr_in endpoint{};
			endpoint.sin_family = AF_INET;
			endpoint.sin_port = htons(static_cast<uint16_t>(service));
			if (parse_ipv4(address.c_str(), &endpoint.sin_addr)) {
				SOCKET socket_fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
				if (socket_fd != INVALID_SOCKET) {
					const int receive_buffer = 4 * 1024 * 1024;
					setsockopt(socket_fd, SOL_SOCKET, SO_RCVBUF,
						reinterpret_cast<const char *>(&receive_buffer), sizeof(receive_buffer));
#ifdef SO_NOSIGPIPE
					const int no_sigpipe = 1;
					setsockopt(socket_fd, SOL_SOCKET, SO_NOSIGPIPE, &no_sigpipe, sizeof(no_sigpipe));
#endif
					if (set_nonblocking(socket_fd)) {
						int result = connect(socket_fd, reinterpret_cast<sockaddr *>(&endpoint),
							sizeof(endpoint));
						if (result == 0 || connect_in_progress()) {
							const auto deadline = Clock::now() + 2s;
							PollFd ready{socket_fd, kPollWrite, 0};
							while (result != 0 && active() && Clock::now() < deadline) {
								if (poll_socket(&ready, 1, 50) <= 0) continue;
								int error = 0;
								socklen_t size = sizeof(error);
								if (getsockopt(socket_fd, SOL_SOCKET, SO_ERROR,
									reinterpret_cast<char *>(&error), &size) == 0 && !error &&
								    (ready.revents & kPollWrite)) result = 0;
								break;
							}
							if (result == 0) receive(socket_fd, active, painter);
						}
					}
					close_socket(socket_fd);
				}
			}
			show_empty(painter, false);
			for (int i = 0; i < 10 && active(); ++i) std::this_thread::sleep_for(50ms);
		}
		net_stop();
	}

	template<class Active>
	void receive(SOCKET fd, Active active, OverlayPainter &painter)
	{
		std::array<uint8_t, 65536 + AV_INPUT_BUFFER_PADDING_SIZE> buffer{};
		std::vector<uint8_t> probe;
		size_t pending = 0;
		std::optional<Decoder> active_decoder(std::in_place);
		std::vector<uint8_t> recent;
		auto last_frame = Clock::now();
		auto last_data = last_frame;
		bool visible = false;
		auto window_start = last_data;
		auto previous_frame = Clock::time_point{};
		auto next_empty_update = last_data;
		std::deque<double> times;
		size_t bytes = 0, frames = 0;
		double bitrate = 0, fps = 0;
		while (active()) {
			auto now = Clock::now();
			if (now - last_frame >= 1500ms) {
				visible = false;
				previous_frame = {};
				times.clear();
			}
			if (!visible && now >= next_empty_update) {
				show_empty(painter, false);
				next_empty_update = now + 200ms;
			}
			if (now - last_data >= 3s) { blog(LOG_DEBUG, "[visor-obs] TCP receive timed out"); break; }
			PollFd ready{fd, kPollRead, 0};
			const int polled = poll_socket(&ready, 1, 50);
			if (polled < 0) break;
			if (!polled) continue;
			int count = recv(fd, reinterpret_cast<char *>(buffer.data()), 65536, 0);
			if (count <= 0) {
				if (count < 0 && recv_would_block()) continue;
				break;
			}
			last_data = Clock::now();
			bytes += count;
			std::fill_n(buffer.data() + count, AV_INPUT_BUFFER_PADDING_SIZE, uint8_t{0});
			const uint8_t *input = buffer.data();
			// The goggles can change codec without closing the connection.
			if (active_decoder->codec) {
				recent.insert(recent.end(), input, input + count);
				size_t start = 0;
				const AVCodecID found = find_codec(recent.data(), recent.size(), start);
				if (found != AV_CODEC_ID_NONE && found != active_decoder->codec->codec_id) {
					blog(LOG_INFO, "[visor-obs] Stream codec changed");
					active_decoder.emplace();
					probe.assign(recent.begin() + start, recent.end());
					recent.clear();
					count = 0;
					pending = 0;
				} else {
					// Keep enough to recognise a header split across two reads.
					recent.erase(recent.begin(), recent.end() - std::min<size_t>(recent.size(), 4));
				}
			}
			Decoder &decoder = *active_decoder;
			if (!decoder.codec) {
				probe.insert(probe.end(), input, input + count);
				size_t start = 0;
				const AVCodecID id = find_codec(probe.data(), probe.size(), start);
				if (id == AV_CODEC_ID_NONE) {
					// A late join can be megabytes away from the next parameter sets.
					// Keep only the start code/header overlap while waiting for them.
					probe.erase(probe.begin(), probe.begin() + start);
					continue;
				}
				if (!decoder.open(id)) break;
				probe.erase(probe.begin(), probe.begin() + start);
				count = static_cast<int>(probe.size());
				probe.resize(probe.size() + AV_INPUT_BUFFER_PADDING_SIZE);
				input = probe.data();
			}
			bool decoded = false;
			while (count > 0 && active()) {
				uint8_t *packet_bytes = nullptr;
				int packet_size = 0;
				const int consumed = av_parser_parse2(decoder.parser, decoder.codec,
					&packet_bytes, &packet_size, input, count, AV_NOPTS_VALUE, AV_NOPTS_VALUE, 0);
				if (consumed < 0 || (!consumed && !packet_size)) { blog(LOG_WARNING, "[visor-obs] Annex B parser made no progress"); return; }
				pending += static_cast<size_t>(consumed);
				if (pending > 8 * 1024 * 1024 || packet_size > 8 * 1024 * 1024) { blog(LOG_WARNING, "[visor-obs] Annex B buffer limit reached"); return; }
				input += consumed;
				count -= consumed;
				if (!packet_size) continue;
				pending = static_cast<size_t>(consumed);
				AVPacket packet{};
				packet.data = packet_bytes;
				packet.size = packet_size;
				if (avcodec_send_packet(decoder.codec, &packet) < 0) continue;
				while (avcodec_receive_frame(decoder.codec, decoder.frame) == 0) {
					// Decode every access unit to keep references intact. Only the
					// latest decoded picture in this receive batch needs conversion.
					av_frame_unref(decoder.latest);
					av_frame_move_ref(decoder.latest, decoder.frame);
					decoded = true;
					++frames;
				}
			}
			probe.clear();
			const auto measured_at = Clock::now();
			const double seconds = std::chrono::duration<double>(measured_at - window_start).count();
			if (seconds >= 1.) {
				bitrate = static_cast<double>(bytes) * 8. / (seconds * 1000000.);
				fps = static_cast<double>(frames) / seconds;
				bytes = frames = 0;
				window_start = measured_at; blog(LOG_DEBUG, "[visor-obs] %.2f Mbps TCP, %.1f decoded FPS", bitrate, fps);
			}
			if (!decoded || !active() || !decoder.convert()) continue;
			last_frame = measured_at;
			bool black = true;
			for (size_t i = 0; i < decoder.pixels.size(); i += 4) {
				if (decoder.pixels[i] > 4 || decoder.pixels[i + 1] > 4 ||
				    decoder.pixels[i + 2] > 4) {
					black = false;
					break;
				}
			}
			// One timestamp per delivered picture, including black pictures.
			if (previous_frame != Clock::time_point{}) {
				times.push_back(std::chrono::duration<double, std::milli>(last_frame - previous_frame).count());
				if (times.size() > 60) times.pop_front();
			}
			previous_frame = last_frame;
			width = decoder.width;
			height = decoder.height;
			if (black) std::fill(decoder.pixels.begin(), decoder.pixels.end(), uint8_t{0});
			painter.draw(decoder.pixels.data(), width, height, get_overlays(), true, bitrate, fps, times);
			publish(decoder.pixels.data());
			visible = true;
		}
	}
};

const char *name(void *) { return obs_module_text("VisorSourceName"); }
void *create(obs_data_t *settings, obs_source_t *obs)
{
	try {
		auto source = std::make_unique<Source>(obs);
		source->update(settings);
		obs_source_set_async_unbuffered(obs, true);
		source->worker = std::jthread([ptr = source.get()](std::stop_token stop) {
			try { ptr->run(stop); }
			catch (...) { obs_source_output_video(ptr->obs, nullptr); }
		});
		return source.release();
	} catch (...) { return nullptr; }
}
void destroy(void *data) { delete static_cast<Source *>(data); }
void defaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, "host", "192.168.60.2");
	obs_data_set_default_int(settings, "port", 9100);
	const int x[] = {34, 8, 8};
	for (int i = 0; i < 3; ++i) {
		obs_data_set_default_bool(settings, overlay_keys[i][0], false);
		obs_data_set_default_int(settings, overlay_keys[i][1], x[i]);
		obs_data_set_default_int(settings, overlay_keys[i][2], 8);
		obs_data_set_default_int(settings, overlay_keys[i][3], i == 1 ? 3 : 2);
		obs_data_set_default_int(settings, overlay_keys[i][4], 100);
		obs_data_set_default_bool(settings, overlay_keys[i][5], true);
	}
}
obs_properties_t *properties(void *)
{
	auto *result = obs_properties_create();
	obs_properties_add_text(result, "host", obs_module_text("Host"), OBS_TEXT_DEFAULT);
	obs_properties_add_int(result, "port", obs_module_text("Port"), 1, 65535, 1);
	for (int i = 0; i < 3; ++i) {
		auto *group = obs_properties_create();
		auto *corner = obs_properties_add_list(group, overlay_keys[i][3], "Pin to corner",
			OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
		const char *corners[] = {"Upper left", "Upper right", "Lower left", "Lower right"};
		for (int position = 0; position < 4; ++position)
			obs_property_list_add_int(corner, corners[position], position);
		obs_properties_add_int_slider(group, overlay_keys[i][1], "Horizontal inset (px)", 0, 1920, 1);
		obs_properties_add_int_slider(group, overlay_keys[i][2], "Vertical inset (px)", 0, 1080, 1);
		obs_properties_add_int_slider(group, overlay_keys[i][4], "Scale (%)", 25, 300, 1);
		obs_properties_add_bool(group, overlay_keys[i][5], "Show background");
		obs_properties_add_group(result, overlay_keys[i][0], overlay_labels[i],
			OBS_GROUP_CHECKABLE, group);
	}
	return result;
}
void update(void *data, obs_data_t *settings)
{
	static_cast<Source *>(data)->update(settings);
}
} // namespace

void register_visor_source()
{
	obs_source_info info{};
	info.id = "visor_native_video";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_ASYNC_VIDEO;
	info.get_name = name;
	info.create = create;
	info.destroy = destroy;
	info.get_defaults = defaults;
	info.get_properties = properties;
	info.update = update;
	obs_register_source(&info);
}





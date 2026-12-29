// UA build: microphone, codec, packets and loudspeaker of the voice between friends, see UATalk.h.
//
// One thread does all the slow things (devices, Opus, sockets), 200 times a second and only while it is needed. The two callbacks
// of the sound system touch nothing but rings with atomic ends. Nothing here reads or changes the match.
//
// A packet, 20 ms of voice: 'R' 'V' | version | flags (1 = the last one) | number of the talk | u16 number of the packet | Opus
#include "Lib/BaseType.h"
#include "GameNetwork/udp.h"		// before the system headers, the compiler breaks on its strlcpy otherwise
#include "MiniAudioManager.h"

#include "GameClient/UASelfTest.h"
#include "GameClient/UATalk.h"
#include "GameNetwork/UARelay.h"

#include <opus.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if defined(__APPLE__)
#include <dlfcn.h>
#include <libproc.h>
#include <unistd.h>
#endif

namespace
{
	typedef std::chrono::steady_clock Clock;
	enum { RATE = 48000, FRAME = RATE / 50, HEAD = 7, PACKET_MOST = 500, BITS = 24000, VERSION = 1, FLAG_LAST = 1 };
	enum { OWN = UATalkDriver::SPEAKERS, VOICES = OWN + 1 };		// the last voice is the player himself on the page of the settings
	enum { TAIL = 200, LOST = 600, LISTEN_LONGEST = 10, UNPLUGGED = 2500 };	// ms, ms, seconds, ms (a Bluetooth headset wakes slowly)
	enum { WAIT_LEAST = 80, WAIT_STEP = 40, WAIT_MOST = 320 };	// ms of voice collected before it is played

	Int since( Clock::time_point t ) { return (Int)std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count(); }

	/// one writer, one reader
	class Ring
	{
	public:
		explicit Ring( size_t size ) : m_data(size) {}
		size_t filled() const { return m_in.load(std::memory_order_acquire) - m_out.load(std::memory_order_acquire); }
		size_t put( const float *from, size_t n )
		{
			const size_t in = m_in.load(std::memory_order_relaxed);
			n = std::min(n, m_data.size() - (in - m_out.load(std::memory_order_acquire)));
			for (size_t i = 0; i < n; ++i)
				m_data[(in + i) % m_data.size()] = from[i];
			m_in.store(in + n, std::memory_order_release);
			return n;
		}
		size_t get( float *to, size_t n )
		{
			const size_t out = m_out.load(std::memory_order_relaxed);
			n = std::min(n, m_in.load(std::memory_order_acquire) - out);
			for (size_t i = 0; i < n; ++i)
				to[i] = m_data[(out + i) % m_data.size()];
			m_out.store(out + n, std::memory_order_release);
			return n;
		}
		void drop() { m_out.store(m_in.load(std::memory_order_acquire), std::memory_order_release); }		///< by the reader
	private:
		std::vector<float> m_data;
		std::atomic<size_t> m_in{0}, m_out{0};
	};

	struct Voice
	{
		explicit Voice( size_t seconds ) : ring(seconds * RATE) {}
		~Voice() { if (decoder) opus_decoder_destroy(decoder); }
		Ring ring;
		std::atomic<bool> plays{false}, dry{false};		///< dry: the ring ran empty while it played
		std::atomic<int> lastSound{-100000};						///< for the plates, ms since the start of the driver
		float smooth = 0.0f;													///< of the callback: the last value, fades out when the ring runs dry
		// the rest belongs to the thread
		OpusDecoder *decoder = nullptr;
		Clock::time_point heard;
		Int talk = -1, wait = WAIT_LEAST;
		UnsignedShort next = 0;
		Bool open = FALSE;														///< a talk goes on
		UnsignedInt packets = 0, gaps = 0;
	};

	std::string utf8( const std::wstring& t )
	{
		std::string s;
		for (const wchar_t *p = t.c_str(); *p; ++p)
		{
			unsigned c = (unsigned)*p;
			if (sizeof(WideChar) == 2 && c >= 0xD800 && c < 0xDC00 && p[1])
				c = 0x10000 + ((c - 0xD800) << 10) + ((unsigned)*++p - 0xDC00);
			if (c < 0x80) s += (char)c;
			else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); }
			else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
			else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
		}
		return s;
	}

	UnicodeString wide( const char *s )
	{
		UnicodeString t;
		const unsigned char *p = (const unsigned char *)s;
		while (*p)
		{
			const int more = *p < 0x80 ? 0 : *p < 0xE0 ? 1 : *p < 0xF0 ? 2 : 3;
			unsigned c = more == 0 ? *p : *p & (0x3F >> more);
			++p;
			for (int i = 0; i < more && (*p & 0xC0) == 0x80; ++i)
				c = c << 6 | (*p++ & 63);
			t.concat(c > 0xFFFF ? L'?' : (WideChar)c);
		}
		return t;
	}

#if defined(__APPLE__)
	/// macOS ends a program that opens the microphone when the app it was started from has no text about it. That app is the starter,
	/// which players install once, so an old one must be recognised before the microphone is touched
	bool appMayAsk()
	{
		static const int answer = [] {
			typedef pid_t (*Responsible)( pid_t );
			const Responsible responsible = (Responsible)dlsym(RTLD_DEFAULT, "responsibility_get_pid_responsible_for_pid");
			pid_t pid = responsible ? responsible(getpid()) : getppid();
			char path[PROC_PIDPATHINFO_MAXSIZE] = "";
			if (pid <= 0 || proc_pidpath(pid, path, sizeof(path)) <= 0)
				return 0;
			std::string app = path;
			const size_t at = app.rfind("/Contents/");
			if (at == std::string::npos)
				return 0;
			FILE *f = fopen((app.substr(0, at) + "/Contents/Info.plist").c_str(), "rb");
			if (!f)
				return 0;
			std::string text(256 * 1024, '\0');
			text.resize(fread(&text[0], 1, text.size(), f));
			fclose(f);
			const bool has = text.find("NSMicrophoneUsageDescription") != std::string::npos;
			fprintf(stderr, "[UA_TALK] started from %s, microphone text: %s\n", app.substr(0, at).c_str(), has ? "yes" : "no");
			return has ? 1 : 0;
		}();
		return answer != 0;
	}

	/// 0 not asked yet, 1 forbidden for this user, 2 refused, 3 allowed, -1 unknown
	int permission( bool ask )
	{
		// by name, because <objc/objc.h> has a BOOL of its own that quarrels with that of the engine
		typedef void *Thing;
		static void *const kit = dlopen("/System/Library/Frameworks/AVFoundation.framework/AVFoundation", RTLD_LAZY);
		static Thing (*const classOf)( const char * ) = (Thing (*)( const char * ))dlsym(RTLD_DEFAULT, "objc_getClass");
		static Thing (*const named)( const char * ) = (Thing (*)( const char * ))dlsym(RTLD_DEFAULT, "sel_registerName");
		static void *const send = dlsym(RTLD_DEFAULT, "objc_msgSend");
		const Thing device = kit && classOf && named && send ? classOf("AVCaptureDevice") : nullptr;
		if (!device)
			return -1;
		static const Thing audio = [] {		// kept for good: this thread has no pool that would free it
			const Thing t = ((Thing (*)( Thing, Thing, const char * ))send)(classOf("NSString"), named("stringWithUTF8String:"), "soun");
			return ((Thing (*)( Thing, Thing ))send)(t, named("retain"));
		}();
		const int state = (int)((long (*)( Thing, Thing, Thing ))send)(device, named("authorizationStatusForMediaType:"), audio);
		if (state == 0 && ask)
			((void (*)( Thing, Thing, Thing, void (^)( signed char ) ))send)(device, named("requestAccessForMediaType:completionHandler:"), audio, ^( signed char ){});
		return state;
	}
#endif

	class Driver final : public UATalkDriver
	{
	public:
		Driver() : m_mic(RATE), m_born(Clock::now()), m_silent(UASelfTest_on())
		{
			for (Int i = 0; i < VOICES; ++i)
				m_voices[i].reset(new Voice(i == OWN ? LISTEN_LONGEST + 1 : 3));
		}

		~Driver() override
		{
			{
				std::lock_guard<std::mutex> lock(m_lock);
				m_quit = true;
			}
			m_wake.notify_all();
			if (m_thread.joinable())
				m_thread.join();
		}

		void plan( const Plan& p ) override
		{
			std::lock_guard<std::mutex> lock(m_lock);
			m_plan = p;
			if ((p.match || p.page) && !m_thread.joinable())
				m_thread = std::thread([this] { run(); });
			if (p.match || p.page)
				m_wake.notify_all();
		}

		Bool speaks( Int slot ) override { return slot >= 0 && slot < SPEAKERS && now() - m_voices[slot]->lastSound.load() < 250; }
		Real level() override { return m_level.load(); }
		UATalkTest test() override { return (UATalkTest)m_test.load(); }
		Trouble trouble() override { return (Trouble)m_trouble.load(); }

		void microphones( std::vector<UnicodeString>& names ) override
		{
			ma_context context;
			ma_device_info *infos = nullptr;
			ma_uint32 count = 0;
			if (!contextOpen(&context))
				return;
			if (ma_context_get_devices(&context, nullptr, nullptr, &infos, &count) == MA_SUCCESS)
				for (ma_uint32 i = 0; i < count; ++i)
					names.push_back(wide(infos[i].name));
			ma_context_uninit(&context);
		}

	private:
		Int now() const { return since(m_born); }

		bool contextOpen( ma_context *context ) const
		{
			const ma_backend nowhere = ma_backend_null;		// the self-test must not be heard
			const ma_context_config config = ma_context_config_init();
			return ma_context_init(m_silent ? &nowhere : nullptr, m_silent ? 1 : 0, &config, context) == MA_SUCCESS;
		}

		// ---- the two callbacks of the sound system

		static void heardMic( ma_device *device, void *, const void *in, ma_uint32 frames )
		{
			((Driver *)device->pUserData)->m_mic.put((const float *)in, frames);
		}

		static void play( ma_device *device, void *out, const void *, ma_uint32 frames )
		{
			Driver &d = *(Driver *)device->pUserData;
			float *to = (float *)out;
			memset(to, 0, frames * sizeof(float));
			float part[512];
			const float volume = d.m_volume.load();
			for (Int v = 0; v < VOICES; ++v)
			{
				Voice& voice = *d.m_voices[v];
				if (voice.plays.load())
					voice.lastSound.store(d.now());
				for (ma_uint32 at = 0; at < frames; at += (ma_uint32)ARRAY_SIZE(part))
				{
					const size_t want = std::min<size_t>(ARRAY_SIZE(part), frames - at);
					size_t got = 0;
					if (voice.plays.load())
					{
						got = voice.ring.get(part, want);
						if (got < want)
						{
							voice.plays.store(false);
							voice.dry.store(true);
						}
					}
					if (got > 0)
						voice.smooth = part[got - 1];
					for (size_t i = got; i < want; ++i)
						part[i] = voice.smooth *= 0.98f;
					for (size_t i = 0; i < want; ++i)
						to[at + i] += part[i] * volume;
				}
			}
			for (ma_uint32 i = 0; i < frames; ++i)
				to[i] = tanhf(to[i]);
		}

		// ---- all below runs in the thread

		void run()
		{
			for (;;)
			{
				Plan p;
				{
					std::unique_lock<std::mutex> lock(m_lock);
					if (!m_quit && !m_plan.match && !m_plan.page)
					{
						lock.unlock();
						closeAll();
						lock.lock();
						m_wake.wait(lock, [this] { return m_quit || m_plan.match || m_plan.page; });
					}
					if (m_quit)
						break;
					p = m_plan;
				}
				m_volume.store(p.volume);
				network(p);
				if (!m_out)
					openLoudspeaker();
				receive(p);
				speak(p);
				page(p);
				std::this_thread::sleep_for(std::chrono::milliseconds(5));
			}
			closeAll();
		}

		void closeAll()
		{
			closeMicrophone();
			m_out.reset();
			if (m_haveContext)
				ma_context_uninit(&m_context);
			m_haveContext = false;
			m_socket.reset();
			m_speaking = false;
			for (std::unique_ptr<Voice>& v : m_voices)		// the callback is gone, the thread may read the rings
			{
				if (v->packets > 0)
					fprintf(stderr, "[UA_TALK] voice %d: %u packets, %u lost, waits %d ms\n", (Int)(&v - m_voices), v->packets, v->gaps, v->wait);
				v->plays = false;
				v->ring.drop();
				v->open = FALSE;
				v->talk = -1;
				v->packets = v->gaps = 0;
				v->wait = WAIT_LEAST;
			}
			m_level = 0.0f;
			m_test = UATALKTEST_IDLE;
			m_outTried = Clock::time_point();
		}

		struct Device
		{
			ma_device d;
			bool good = false;
			~Device() { if (good) ma_device_uninit(&d); }
		};

		bool context()
		{
			if (!m_haveContext)
				m_haveContext = contextOpen(&m_context);
			return m_haveContext;
		}

		void openLoudspeaker()
		{
			if (m_outTried != Clock::time_point() && since(m_outTried) < 3000)
				return;
			m_outTried = Clock::now();
			if (!context())
				return;
			std::unique_ptr<Device> out(new Device);
			ma_device_config c = ma_device_config_init(ma_device_type_playback);
			c.playback.format = ma_format_f32;
			c.playback.channels = 1;
			c.sampleRate = RATE;
			c.periodSizeInMilliseconds = 10;
			c.pUserData = this;
			c.dataCallback = playThunk;
			out->good = ma_device_init(&m_context, &c, &out->d) == MA_SUCCESS;
			if (out->good && ma_device_start(&out->d) == MA_SUCCESS)
				m_out = std::move(out);
			else
				fprintf(stderr, "[UA_TALK] no loudspeaker\n");
		}

		static void playThunk( ma_device *device, void *out, const void *in, ma_uint32 frames ) { play(device, out, in, frames); }
		static void micThunk( ma_device *device, void *out, const void *in, ma_uint32 frames ) { heardMic(device, out, in, frames); }

		void closeMicrophone()
		{
			m_in.reset();
			m_mic.drop();
		}

		bool openMicrophone( const Plan& p )
		{
			const std::string name = utf8(p.microphone);
			if (m_in && name != m_inName)
				closeMicrophone();
			if (!m_in)
			{
				m_inName = name;
				if (!context())
				{
					m_trouble = NO_MICROPHONE;
					return false;
				}
				std::unique_ptr<Device> in(new Device);
				ma_device_config c = ma_device_config_init(ma_device_type_capture);
				c.capture.format = ma_format_f32;
				c.capture.channels = 1;
				c.sampleRate = RATE;
				c.periodSizeInMilliseconds = 10;
				c.pUserData = this;
				c.dataCallback = micThunk;
				ma_device_info *infos = nullptr;
				ma_uint32 count = 0;
				if (!name.empty() && ma_context_get_devices(&m_context, nullptr, nullptr, &infos, &count) == MA_SUCCESS)
					for (ma_uint32 i = 0; i < count; ++i)
						if (name == infos[i].name)
							c.capture.pDeviceID = &infos[i].id;
				in->good = ma_device_init(&m_context, &c, &in->d) == MA_SUCCESS;
				if (!in->good)
				{
					m_trouble = NO_MICROPHONE;
					fprintf(stderr, "[UA_TALK] the microphone does not open\n");
					return false;
				}
				m_in = std::move(in);
			}
			m_mic.drop();
			if (ma_device_start(&m_in->d) != MA_SUCCESS)
			{
				closeMicrophone();
				m_trouble = NO_MICROPHONE;
				return false;
			}
			return true;
		}

		/// FALSE = this computer does not let us; asks for the permission once, at the start of a match or on the page
		bool allowed()
		{
#if defined(__APPLE__)
			if (m_silent)
				return true;
			if (!appMayAsk())
			{
				m_trouble = OLD_APP;
				return false;
			}
			const int state = permission(!m_asked);
			m_asked = true;
			if (state == 1 || state == 2)
				m_trouble = REFUSED;
			else if (state == 0)
				m_trouble = ASKS;									// the question of the system is on the screen
			else if (m_trouble.load() == REFUSED || m_trouble.load() == ASKS)
				m_trouble = FINE;
			return state == 3 || state == -1;
#else
			return true;
#endif
		}

		void network( const Plan& p )
		{
			if (!p.match)
			{
				m_socket.reset();
				return;
			}
			if (m_socket || (m_socketTried != Clock::time_point() && since(m_socketTried) < 5000))
				return;
			m_socketTried = Clock::now();
			allowed();
			std::unique_ptr<UDP> s(new UDP);
			if (s->Bind(p.localIP, PORT) == UDP::OK)
				m_socket = std::move(s);
			else
				fprintf(stderr, "[UA_TALK] port %d is taken\n", (Int)PORT);
		}

		void send( const Plan& p, const unsigned char *data, Int size )
		{
			if (!m_socket)
				return;
			for (Int i = 0; i < SPEAKERS; ++i)
				if (p.friends[i] != 0)
				{
					if (UARelay_enabled())
						UARelay_ride(data, size, p.friends[i], PORT, PORT);
					else
						m_socket->Write(data, size, p.friends[i], PORT);
				}
		}

		/// the voice as loud as that of everybody else, whatever the microphone is set to
		void even( float *f )
		{
			float sum = 0.0f;
			bool any = false;
			for (Int i = 0; i < FRAME; ++i)
			{
				sum += f[i] * f[i];
				any |= f[i] != 0.0f;
			}
			const float rms = sqrtf(sum / FRAME);
			if (any)
				m_zeros = 0;
			else if (++m_zeros == 40)						// 0.8 s of pure nothing: no microphone does that, a refused permission does
				m_trouble = SILENT_MICROPHONE;
			if (any && (m_trouble.load() == SILENT_MICROPHONE || m_trouble.load() == NO_MICROPHONE))
				m_trouble = FINE;
			if (rms > 0.0025f)									// words, not the noise of the room
			{
				const float wanted = std::min(8.0f, std::max(0.4f, 0.12f / rms));
				m_gain += (wanted - m_gain) * (wanted < m_gain ? 0.30f : 0.06f);
			}
			for (Int i = 0; i < FRAME; ++i)
			{
				const float x = f[i] * m_gain, a = fabsf(x);
				f[i] = a <= 0.7f ? x : copysignf(0.7f + 0.29f * tanhf((a - 0.7f) / 0.29f), x);
			}
			m_level = std::min(1.0f, sqrtf(rms * m_gain) * 1.9f);
		}

		void speak( const Plan& p )
		{
			const bool toPage = p.page, wanted = p.hold && (toPage || p.match);
			if (wanted)
				m_released = Clock::now();
			if (wanted && !m_speaking && !m_refusedHold)
			{
				if (!allowed() || !openMicrophone(p))
					m_refusedHold = true;						// once a press, not 200 times a second
				else
				{
					if (!m_encoder)
					{
						int error = 0;
						m_encoder = opus_encoder_create(RATE, 1, OPUS_APPLICATION_VOIP, &error);
						if (!m_encoder)
							return;
						opus_encoder_ctl(m_encoder, OPUS_SET_BITRATE(BITS));
						opus_encoder_ctl(m_encoder, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
						opus_encoder_ctl(m_encoder, OPUS_SET_COMPLEXITY(5));
					}
					opus_encoder_ctl(m_encoder, OPUS_RESET_STATE);
					m_speaking = true;
					m_speakingToPage = toPage;
					m_started = m_fed = Clock::now();
					m_zeros = 0;
					++m_talk;
					m_number = 0;
					if (toPage)
						hear(OWN, nullptr, 0, TRUE, 0, 0);
				}
			}
			if (!wanted)
				m_refusedHold = false;
			if (!m_speaking)
			{
				m_level = 0.0f;
				return;
			}
			// the last word is not cut off; the page has room for some seconds only
			const bool last = (!wanted && since(m_released) >= TAIL) || m_speakingToPage != toPage
				|| (m_speakingToPage && since(m_started) > LISTEN_LONGEST * 1000);
			float f[FRAME];
			while (m_mic.filled() >= FRAME)
			{
				m_mic.get(f, FRAME);
				m_fed = Clock::now();
				if (m_silent)
					for (Int i = 0; i < FRAME; ++i, ++m_tone)		// the self-test has no microphone: something like a voice
						f[i] = 0.1f * sinf(m_tone * 2.0f * 3.14159265f * 200.0f / RATE) * (1.0f + sinf(m_tone * 2.0f * 3.14159265f * 3.0f / RATE));
				even(f);
				packet(p, f, false);
			}
			if (since(m_fed) > UNPLUGGED)
			{
				closeMicrophone();
				m_trouble = NO_MICROPHONE;
				m_speaking = false;
				m_refusedHold = wanted;
				fprintf(stderr, "[UA_TALK] the microphone is gone\n");
				return;
			}
			if (last)
			{
				memset(f, 0, sizeof(f));
				packet(p, f, true);
				ma_device_stop(&m_in->d);
				m_mic.drop();
				m_speaking = false;
				m_refusedHold = wanted;								// too long on the page: press again
				fprintf(stderr, "[UA_TALK] said %u packets, gain %.1f, trouble %d\n", (UnsignedInt)m_number, m_gain, m_trouble.load());
			}
		}

		void packet( const Plan& p, const float *f, bool last )
		{
			unsigned char data[PACKET_MOST];
			const int size = opus_encode_float(m_encoder, f, FRAME, data + HEAD, PACKET_MOST - HEAD);
			if (size <= 0)
				return;
			data[0] = 'R'; data[1] = 'V'; data[2] = VERSION;
			data[3] = last ? FLAG_LAST : 0;
			data[4] = m_talk;
			data[5] = (unsigned char)(m_number >> 8);
			data[6] = (unsigned char)m_number;
			++m_number;
			if (m_speakingToPage)
				hear(OWN, data + HEAD, size, last, m_talk, (UnsignedShort)(m_number - 1));
			else
				send(p, data, HEAD + size);
		}

		void receive( const Plan& p )
		{
			unsigned char data[2048];
			while (m_socket)
			{
				sockaddr_in from;
				memset(&from, 0, sizeof(from));
				const Int n = m_socket->Read(data, sizeof(data), &from);
				if (n <= 0)
					break;
				if (n <= HEAD || n > PACKET_MOST || data[0] != 'R' || data[1] != 'V' || data[2] != VERSION)
					continue;
				const UnsignedInt ip = ntohl(from.sin_addr.s_addr);
				for (Int i = 0; i < SPEAKERS; ++i)
					if (p.friends[i] != 0 && p.friends[i] == ip)
					{
						m_quiet[i] = p.muted[i] != FALSE;
						hear(i, data + HEAD, n - HEAD, (data[3] & FLAG_LAST) != 0, data[4], (UnsignedShort)(data[5] << 8 | data[6]));
						break;
					}
			}
			for (Int i = 0; i < SPEAKERS; ++i)
				ready(*m_voices[i]);
		}

		/// one packet of a voice
		void hear( Int who, const unsigned char *data, Int size, Bool last, Int talk, UnsignedShort number )
		{
			Voice& v = *m_voices[who];
			if (!v.decoder)
			{
				int error = 0;
				v.decoder = opus_decoder_create(RATE, 1, &error);
				if (!v.decoder)
					return;
			}
			if (!data)			// the page begins anew
			{
				v.plays = false;
				v.ring.drop();
				return;
			}
			if (talk != v.talk)
			{
				if (!v.open && v.wait > WAIT_LEAST)		// it went well for a whole talk: less delay again
					v.wait -= WAIT_STEP / 2;
				v.talk = talk;
				v.next = number;
				v.open = TRUE;
				v.dry = false;
				opus_decoder_ctl(v.decoder, OPUS_RESET_STATE);
			}
			const Int ahead = (Short)(UnsignedShort)(number - v.next);
			if (ahead < 0)
				return;				// too late, its place is filled
			v.heard = Clock::now();
			++v.packets;
			float f[FRAME];
			for (Int i = 0; i < std::min(ahead, 5); ++i, ++v.gaps)
				if (opus_decode_float(v.decoder, nullptr, 0, f, FRAME, 0) == FRAME)
					keep(who, f);
			if (opus_decode_float(v.decoder, data, size, f, FRAME, 0) == FRAME)
				keep(who, f);
			v.next = (UnsignedShort)(number + 1);
			if (last)
				v.open = FALSE;
		}

		void keep( Int who, const float *f )
		{
			Voice& v = *m_voices[who];
			if (who < SPEAKERS && m_quiet[who])
				v.lastSound = now();			// the table of the players shows that a muted one speaks
			else
				v.ring.put(f, FRAME);
		}

		/// a voice begins when enough of it is there, or all of it
		void ready( Voice& v )
		{
			if (v.open && since(v.heard) > LOST)
				v.open = FALSE;
			if (v.dry.exchange(false) && v.open)
				v.wait = std::min<Int>(WAIT_MOST, v.wait + WAIT_STEP);
			if (!v.plays && v.ring.filled() > 0 && (!v.open || v.ring.filled() >= (size_t)v.wait * (RATE / 1000)))
				v.plays = true;
		}

		void page( const Plan& p )
		{
			Voice& own = *m_voices[OWN];
			if (!p.page)
			{
				if (own.plays || own.ring.filled() > 0)
					own.plays = own.ring.filled() > 0;		// the rest is let out quickly enough
				m_test = UATALKTEST_IDLE;
				return;
			}
			if (m_speaking)
				m_test = UATALKTEST_LISTENS;
			else
			{
				if (!own.plays && own.ring.filled() > 0)
					own.plays = true;
				m_test = own.plays ? UATALKTEST_PLAYS : UATALKTEST_IDLE;
			}
		}

		std::mutex m_lock;														///< m_plan, m_quit
		std::condition_variable m_wake;
		Plan m_plan;
		bool m_quit = false;
		std::thread m_thread;

		Ring m_mic;
		std::unique_ptr<Voice> m_voices[VOICES];
		std::atomic<float> m_volume{1.0f}, m_level{0.0f};
		std::atomic<int> m_test{UATALKTEST_IDLE}, m_trouble{FINE};
		const Clock::time_point m_born;
		const bool m_silent;

		ma_context m_context;
		bool m_haveContext = false, m_asked = false;
		std::unique_ptr<Device> m_in, m_out;
		std::string m_inName;
		std::unique_ptr<UDP> m_socket;
		Clock::time_point m_outTried, m_socketTried, m_released, m_started, m_fed;
		OpusEncoder *m_encoder = nullptr;
		bool m_speaking = false, m_speakingToPage = false, m_refusedHold = false;
		bool m_quiet[SPEAKERS] = {};
		unsigned char m_talk = 0;
		UnsignedShort m_number = 0;
		Int m_zeros = 0;
		UnsignedInt m_tone = 0;
		float m_gain = 2.0f;
	};
}

UATalkDriver *UATalkDriver_create() { return new Driver; }

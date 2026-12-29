#pragma once
// UA build, self-test only: how long the graphics card works on each kind of render pass. "the graphics card works" says how
// much a picture costs, this says what of it. Apple's cards take the time at the start and the end of the two stages of a pass;
// the stages of different passes overlap, so the parts may add up to more than the picture.
#import <Metal/Metal.h>
#include "../../../../GameEngine/Include/Common/UASpike.h"
#include <algorithm>
#include <map>
#include <mutex>
#include <string>
#include <vector>

class UAPassTimer
{
public:
	/// a new render pass is about to be opened
	void pass(id<MTLDevice> device, MTLRenderPassDescriptor *rpd, unsigned width, unsigned height, unsigned samples)
	{
		if (!UASpike::on())
			return;
		if (@available(macOS 11.0, *))
		{
			if (!m_asked)
			{
				m_asked = true;
				if ([device supportsCounterSampling:MTLCounterSamplingPointAtStageBoundary])
					for (id<MTLCounterSet> set in device.counterSets)
						if ([set.name isEqualToString:MTLCommonCounterSetTimestamp])
							m_set = set;
				if (!m_set)
					fprintf(stderr, "[GPU] this card does not time its passes\n");
			}
			if (!m_set || m_names.size() >= MOST)
				return;
			if (!m_buffer)
			{
				MTLCounterSampleBufferDescriptor *desc = [[MTLCounterSampleBufferDescriptor alloc] init];
				desc.counterSet = m_set;
				desc.storageMode = MTLStorageModeShared;
				desc.sampleCount = MOST * 4;
				NSError *error = nil;
				m_buffer = [device newCounterSampleBufferWithDescriptor:desc error:&error];
				if (!m_buffer)
				{
					m_set = nil;
					fprintf(stderr, "[GPU] no room to time the passes\n");
					return;
				}
			}
			const NSUInteger first = m_names.size() * 4;
			MTLRenderPassSampleBufferAttachmentDescriptor *at = rpd.sampleBufferAttachments[0];
			at.sampleBuffer = m_buffer;
			at.startOfVertexSampleIndex = first;
			at.endOfVertexSampleIndex = first + 1;
			at.startOfFragmentSampleIndex = first + 2;
			at.endOfFragmentSampleIndex = first + 3;
			char name[128];
			snprintf(name, sizeof(name), "%s, %ux%u%s", UASpike::s_now ? UASpike::s_now : "elsewhere", width, height, samples > 1 ? " smooth" : "");
			m_names.push_back(name);
		}
	}

	/// the picture is complete, before its command buffer is committed
	void picture(id<MTLCommandBuffer> commands)
	{
		if (m_names.empty())
			return;
		if (@available(macOS 11.0, *))
		{
			id<MTLCounterSampleBuffer> buffer = m_buffer;
			const std::vector<std::string> names = std::move(m_names);
			m_names.clear();
			m_buffer = nil;									// the card still writes into it: every picture has its own
			[commands addCompletedHandler:^(id<MTLCommandBuffer> done) {
				NSData *data = [buffer resolveCounterRange:NSMakeRange(0, names.size() * 4)];
				if (data && data.length >= names.size() * 4 * sizeof(MTLCounterResultTimestamp))
					add(names, static_cast<const MTLCounterResultTimestamp *>(data.bytes), (done.GPUEndTime - done.GPUStartTime) * 1000.0);
			}];
		}
	}

private:
	static constexpr size_t MOST = 96;
	struct Sum { double vertex = 0.0, pixel = 0.0; int passes = 0; };

	static void add(const std::vector<std::string> &names, const MTLCounterResultTimestamp *t, double ms)
	{
		uint64_t from = ~0ull, to = 0;
		for (size_t i = 0; i < names.size() * 4; ++i)
			if (t[i].timestamp != MTLCounterErrorValue && t[i].timestamp != 0)
				{ from = (std::min)(from, (uint64_t)t[i].timestamp); to = (std::max)(to, (uint64_t)t[i].timestamp); }
		if (to <= from)
			return;
		const double unit = ms / double(to - from);			// the ticks of the card, brought to the time of the picture
		const auto span = [&](size_t a) {
			const uint64_t b = t[a].timestamp, e = t[a + 1].timestamp;
			return b == MTLCounterErrorValue || e == MTLCounterErrorValue || b == 0 || e <= b ? 0.0 : double(e - b) * unit;
		};
		static std::mutex s_lock;
		static std::map<std::string, Sum> s_sums;
		static int s_pictures = 0;
		static UASpike::Clock::time_point s_since = UASpike::Clock::now();
		std::lock_guard<std::mutex> hold(s_lock);
		for (size_t i = 0; i < names.size(); ++i)
		{
			Sum &s = s_sums[names[i]];
			s.vertex += span(i * 4);
			s.pixel += span(i * 4 + 2);
			++s.passes;
		}
		++s_pictures;
		if (std::chrono::duration<double>(UASpike::Clock::now() - s_since).count() < 5.0)
			return;
		s_since = UASpike::Clock::now();
		for (const auto &[name, s] : s_sums)
			if ((s.vertex + s.pixel) / s_pictures >= 0.03)
				fprintf(stderr, "[GPU] %s: %.1f passes a picture, vertices %.2f ms, pixels %.2f ms\n", name.c_str(),
					double(s.passes) / s_pictures, s.vertex / s_pictures, s.pixel / s_pictures);
		s_sums.clear();
		s_pictures = 0;
	}

	bool m_asked = false;
	id<MTLCounterSet> m_set = nil;
	id<MTLCounterSampleBuffer> m_buffer = nil;
	std::vector<std::string> m_names;
};

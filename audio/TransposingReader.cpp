/* -*- c-basic-offset: 4 indent-tabs-mode: nil -*-  vi:set ts=8 sts=4 sw=4: */

/*
    Sonic Visualiser
    An audio file viewer and annotation editor.
    Centre for Digital Music, Queen Mary, University of London.
    
    This program is free software; you can redistribute it and/or
    modify it under the terms of the GNU General Public License as
    published by the Free Software Foundation; either version 2 of the
    License, or (at your option) any later version.  See the file
    COPYING included with this distribution for more information.
*/

#include "TransposingReader.h"

#include <rubberband/RubberBandStretcher.h>

#include <algorithm>
#include <cmath>

using namespace RubberBand;

namespace sv {

static const sv_frame_t blockSize = 1024;

// More than AudioCallbackPlaySource ever has buffered, which is what it
// may come back for
static const sv_frame_t framesToKeep = 160000;

TransposingReader::TransposingReader(sv_samplerate_t sampleRate, int channels,
                                     double pitchRatio, Source source) :
    m_channels(channels),
    m_source(source),
    m_kept(channels),
    m_start(-1),
    m_nextIn(0),
    m_toDrop(0)
{
    // The finer engine whatever the preference for time-stretching says:
    // the faster one gives a steady tone up to 20 cents off the pitch
    // asked for, and what is played here is there to be sung to.
    //
    // And not its default way of going up in pitch, the fast one, which
    // costs less far up but is less exact in time. Before Rubber Band 3.2
    // it also gives a start delay that is wrong: an octave up, what comes
    // out is 28 ms early
    m_stretcher.reset(new RubberBandStretcher
                      (size_t(round(sampleRate)), size_t(channels),
                       RubberBandStretcher::OptionProcessRealTime |
                       RubberBandStretcher::OptionEngineFiner |
                       RubberBandStretcher::OptionPitchHighConsistency,
                       1.0, pitchRatio));
    m_stretcher->setMaxProcessSize(size_t(blockSize));
}

TransposingReader::~TransposingReader()
{
}

void
TransposingReader::clear()
{
    m_start = -1;
}

sv_frame_t
TransposingReader::end() const
{
    return m_start + sv_frame_t(m_kept[0].size());
}

void
TransposingReader::restart(sv_frame_t at)
{
    m_stretcher->reset();

    for (auto &channel : m_kept) channel.clear();
    m_start = at;

    // The stretcher wants this much before the first frame that matters.
    // It is given what the source has there, rather than silence, so
    // that audio picked up in mid-song does not begin with a fade
    m_nextIn = at - sv_frame_t(m_stretcher->getPreferredStartPad());
    m_toDrop = sv_frame_t(m_stretcher->getStartDelay());
}

void
TransposingReader::processBlock()
{
    std::vector<floatvec_t> in(m_channels, floatvec_t(blockSize, 0.f));

    // Silence before the source begins, and after it ends
    sv_frame_t silent = std::min(blockSize, std::max(sv_frame_t(0), -m_nextIn));
    if (silent < blockSize) {
        auto data = m_source(m_nextIn + silent, blockSize - silent);
        for (int c = 0; c < m_channels && c < int(data.size()); ++c) {
            auto n = std::min(sv_frame_t(data[c].size()), blockSize - silent);
            std::copy(data[c].begin(), data[c].begin() + n,
                      in[c].begin() + silent);
        }
    }
    m_nextIn += blockSize;

    std::vector<const float *> inPtrs;
    for (const auto &channel : in) inPtrs.push_back(channel.data());
    m_stretcher->process(inPtrs.data(), size_t(blockSize), false);

    int available = 0;
    while ((available = m_stretcher->available()) > 0) {

        std::vector<floatvec_t> out(m_channels, floatvec_t(available, 0.f));
        std::vector<float *> outPtrs;
        for (auto &channel : out) outPtrs.push_back(channel.data());

        sv_frame_t got = sv_frame_t
            (m_stretcher->retrieve(outPtrs.data(), size_t(available)));
        if (got == 0) break;

        sv_frame_t dropped = std::min(got, m_toDrop);
        m_toDrop -= dropped;
        for (int c = 0; c < m_channels; ++c) {
            m_kept[c].insert(m_kept[c].end(),
                             out[c].begin() + dropped, out[c].begin() + got);
        }
    }
}

std::vector<floatvec_t>
TransposingReader::read(sv_frame_t start, sv_frame_t count)
{
    if (m_start < 0 || start < m_start || start > end()) {
        restart(start);
    }

    while (end() < start + count) {
        processBlock();
    }

    std::vector<floatvec_t> result;
    for (const auto &channel : m_kept) {
        auto from = channel.begin() + (start - m_start);
        result.push_back(floatvec_t(from, from + count));
    }

    // Not at every read, as what is left has to be moved down
    sv_frame_t kept = sv_frame_t(m_kept[0].size());
    if (kept > framesToKeep * 2) {
        sv_frame_t excess = kept - framesToKeep;
        for (auto &channel : m_kept) {
            channel.erase(channel.begin(), channel.begin() + excess);
        }
        m_start += excess;
    }

    return result;
}

} // end namespace sv

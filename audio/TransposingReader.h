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

#ifndef SV_TRANSPOSING_READER_H
#define SV_TRANSPOSING_READER_H

#include "base/BaseTypes.h"

#include <functional>
#include <memory>
#include <vector>

namespace RubberBand {
    class RubberBandStretcher;
}

namespace sv {

/**
 * Reads audio shifted in pitch and left at its own speed, using Rubber
 * Band. Frame f of what it returns is the sound of frame f of the
 * source: the delay of the shifter is made up for by reading that far
 * ahead, so that what is read can be mixed with other audio, and
 * recorded against, as the source itself could.
 *
 * Reading on from where the last read ended is what costs least. A read
 * from anywhere else starts the shifter afresh, except from within the
 * last few seconds read, which are kept: AudioCallbackPlaySource reads
 * again what it has buffered whenever a play parameter changes, and
 * shifting that again would be both slow and audible, as no two runs of
 * the shifter give the same waveform.
 *
 * Not for a real-time thread, and not thread-safe.
 */
class TransposingReader
{
public:
    /**
     * Read up to count frames of all channels of the source, from a
     * start frame that is never negative. Fewer mean that the source
     * ends there.
     */
    typedef std::function<std::vector<floatvec_t>(sv_frame_t start,
                                                  sv_frame_t count)> Source;

    /**
     * pitchRatio is that of the frequencies returned to those of the
     * source: 2.0 for an octave up.
     */
    TransposingReader(sv_samplerate_t sampleRate, int channels,
                      double pitchRatio, Source source);
    ~TransposingReader();

    /**
     * Read count frames of each channel from the given frame. Always
     * returns count, silent where the source has nothing.
     */
    std::vector<floatvec_t> read(sv_frame_t start, sv_frame_t count);

    /**
     * Forget what was read, as when the source may have changed.
     */
    void clear();

    TransposingReader(const TransposingReader &)=delete;
    TransposingReader &operator=(const TransposingReader &)=delete;

private:
    std::unique_ptr<RubberBand::RubberBandStretcher> m_stretcher;
    int m_channels;
    Source m_source;

    // What has been read and kept: the frames from m_start on, the last
    // of which is the last the stretcher has returned
    std::vector<floatvec_t> m_kept;
    sv_frame_t m_start;

    // The next frame to go into the stretcher, and how much of its
    // output is still its own delay
    sv_frame_t m_nextIn;
    sv_frame_t m_toDrop;

    sv_frame_t end() const;
    void restart(sv_frame_t at);
    void processBlock();
};

} // end namespace sv

#endif

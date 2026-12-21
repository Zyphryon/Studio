// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
// Copyright (C) 2021-2026 by Agustin L. Alvarez. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
//
// For a copy, see <https://opensource.org/licenses/MIT>.
// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

#pragma once

// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
// [  HEADER  ]
// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

#include "Sound/Sample.hpp"

// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
// [   CODE   ]
// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

namespace Studio::Sound
{
    /// \brief Decodes a source sound file into interleaved floating-point frames at the mixer's rate.
    class Importer final
    {
    public:

        /// \brief The source file extensions this importer accepts.
        static constexpr Text kTypes[] =
        {
            "flac", "mp3", "wav"
        };

    public:

        /// \brief Checks whether a source extension is one this importer reads.
        ///
        /// \param Type The source extension, without its dot.
        /// \return `true` if the extension is accepted, otherwise `false`.
        static Bool Accepts(Text Type);

        /// \brief Decodes a source sound and resamples it to the mixer's rate.
        ///
        /// \param Source The encoded source bytes.
        /// \param Type   The source extension.
        /// \param Loop   `true` to resample the sound round its own ends, `false` to read silence past them.
        /// \return The decoded sample, or an empty sample on failure.
        static Sample Import(ConstSpan<Byte> Source, Text Type, Bool Loop);

    private:

        /// \brief The zero crossings the resampling kernel spans on each side of its centre.
        static constexpr Real64 kCrossings = 64.0;

        /// \brief The shape of the Kaiser window over the kernel, which holds its stopband about 100 dB down.
        static constexpr Real64 kBeta      = 10.0;

        /// \brief The cutoff of the kernel, as a share of the lower of the source's and the mixer's Nyquist rates.
        static constexpr Real64 kBandwidth = 0.95;

        /// \brief Converts decoded frames to the mixer's rate through a Kaiser-windowed sinc filter.
        ///
        /// \param Samples   The interleaved frames, moved through untouched when already at the mixer's rate.
        /// \param Frequency The rate the frames are clocked at, in hertz.
        /// \param Stride    The number of channels in a frame, refused above the mixer's.
        /// \param Frames    The number of frames.
        /// \param Loop      `true` to read the frames round past both ends, `false` to read silence there.
        /// \return The sample at the mixer's rate, or an empty sample for a layout the mixer cannot play.
        static Sample Resample(AnyRef<Blob> Samples, UInt32 Frequency, UInt16 Stride, UInt64 Frames, Bool Loop);
    };
}
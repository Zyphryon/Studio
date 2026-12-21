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

#include <Zyphryon.Graphic/Types.hpp>

// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
// [   CODE   ]
// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

namespace Studio::Texture
{
    /// \brief Represents the settings a source image is baked into a native texture with.
    struct Profile final
    {
        /// \brief Represents a width and a height, both zero when the switch was not given.
        struct Extent final
        {
            /// The size across.
            UInt16 Width  = 0;

            /// The size down.
            UInt16 Height = 0;

            /// \brief Checks whether the extent was given at all.
            ///
            /// \return `true` if both sides are above zero, otherwise `false`.
            ZY_INLINE Bool IsValid() const
            {
                return Width > 0 && Height > 0;
            }

            /// \brief Reads an extent written as `<width>x<height>`, with nothing after it.
            ///
            /// \param Value  The text to read.
            /// \param Output Receives the extent, left untouched when the text is not one.
            /// \return `true` if both sides are whole numbers from 1 to 65535, otherwise `false`.
            static Bool Parse(Text Value, Ref<Extent> Output);

            /// \brief Reads an extent typed as `<width>x<height>`.
            ///
            /// \param Environment The parsed switches.
            /// \param Name        The switch name, without its dashes.
            /// \return The extent, or an invalid one if the switch is missing or malformed.
            static Extent From(ConstRef<Environment> Environment, Text Name);
        };

        /// The format to write, or `Unspecified` to keep the source's own depth and channel count.
        ZyGraphic::TextureFormat Format   = ZyGraphic::TextureFormat::Unspecified;

        /// `true` to generate a full mip chain down to 1x1, `false` to write the base level alone.
        Bool                     Mipmaps  = false;

        /// `true` if alpha is opacity, which bleeds colour into clear texels and weighs mips, `false` if it holds data.
        Bool                     Opacity  = false;

        /// The alpha an alpha test cuts at, whose share of passing texels every mip keeps, or zero to keep none.
        Real32                   Cutoff   = 0.0f;

        /// `true` if the texels are tangent-space normals, renormalised in every mip, `false` for anything else.
        Bool                     Normal   = false;

        /// `true` if the source holds linear values, `false` for colour art authored in sRGB.
        Bool                     Linear   = true;

        /// `true` to LZ4-compress the payload when it comes out smaller, `false` to store it raw.
        Bool                     Compress = true;

        /// `true` to write a lone 2D image as a one-slice array for array-only shaders, `false` to keep it 2D.
        Bool                     Layered  = false;

        /// The grid a cube atlas packs its six faces in, counted in faces.
        Extent                   Cube;

        /// The size of one slice of an array atlas, counted in texels.
        Extent                   Slice;

        /// \brief Gets the layout to write, a lone 2D texture becoming an array if \ref Layered.
        ///
        /// \param Layout The layout the slices were decoded or packed as.
        /// \return The layout to write.
        ZY_INLINE ZyGraphic::TextureLayout GetLayout(ZyGraphic::TextureLayout Layout) const
        {
            if (Layered && Layout == ZyGraphic::TextureLayout::Texture2D)
            {
                return ZyGraphic::TextureLayout::Texture2DArray;
            }
            return Layout;
        }

        /// \brief Reads the settings from a command line.
        ///
        /// \param Environment The parsed switches.
        /// \return The settings, left at their defaults where a switch is missing.
        static Profile From(ConstRef<Environment> Environment);

        /// \brief Reads the settings from a command line over ones already held, as a tracker holds its own.
        ///
        /// \param Environment The parsed switches.
        /// \param Base        The settings to start from.
        /// \return The settings, left as \p Base has them where a switch is missing.
        static Profile From(ConstRef<Environment> Environment, ConstRef<Profile> Base);
    };
}
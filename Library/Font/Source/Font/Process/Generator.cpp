// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
// Copyright (C) 2021-2026 by Agustin L. Alvarez. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
//
// For a copy, see <https://opensource.org/licenses/MIT>.
// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
// [  HEADER  ]
// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

#include "Generator.hpp"
#include <msdfgen.h>
#include <core/ShapeDistanceFinder.h>

// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
// [   CODE   ]
// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

namespace Studio::Font
{
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    void Generator::Generate(Ref<msdfgen::Shape> Outline, Real32 Range, Real32 Angle, Ref<Field> Output)
    {
        Output.Width  = 0;
        Output.Height = 0;
        Output.Bounds = Rect();
        Output.Texels.Clear();

        if (Outline.contours.empty())
        {
            return;
        }

        Outline.normalize();

        const msdfgen::Shape::Bounds Box = Outline.getBounds();

        // An outline with no area draws nothing, and stb_truetype may even leave its lone point anywhere.
        if (Box.r <= Box.l || Box.t <= Box.b)
        {
            return;
        }

        // The shape is only ever reversed whole: reorienting contours one by one flips one stroke of an
        // overlapping pair, as variable fonts have, and punches a hole where they cross.
        const msdfgen::Point2 Outside(Box.l - (Box.r - Box.l) - 1.0, Box.b - (Box.t - Box.b) - 1.0);

        if (msdfgen::SimpleTrueShapeDistanceFinder::oneShotDistance(Outline, Outside) > 0.0)
        {
            for (Ref<msdfgen::Contour> Loop : Outline.contours)
            {
                Loop.reverse();
            }
        }

        // Ink-trap colouring stays consistent even where the short edges of an ink trap or a serif are lost.
        msdfgen::edgeColoringInkTrap(Outline, Angle);

        const Real32 Half = Range * 0.5f;

        const Real32 SpanX  = static_cast<Real32>(Box.r - Box.l) + Range;
        const Real32 SpanY  = static_cast<Real32>(Box.t - Box.b) + Range;

        const UInt32 Width  = static_cast<UInt32>(Ceil(SpanX));
        const UInt32 Height = static_cast<UInt32>(Ceil(SpanY));

        // Rounding the box out to whole pixels leaves a little slack, which is split evenly so the glyph stays
        // centred in its cell.
        const Real32 OriginX = (static_cast<Real32>(Box.l) - Half) - (static_cast<Real32>(Width)  - SpanX) * 0.5f;
        const Real32 OriginY = (static_cast<Real32>(Box.b) - Half) - (static_cast<Real32>(Height) - SpanY) * 0.5f;

        Output.Bounds = Rect(
            OriginX, OriginY, OriginX + static_cast<Real32>(Width), OriginY + static_cast<Real32>(Height));

        // One texel more than the box on each axis, so the first and last texel centres land exactly on the box's
        // edges. The atlas coordinates written later are inset by half a texel to match.
        Output.Width  = Width  + 1;
        Output.Height = Height + 1;

        // msdfgen samples texel centres, so shifting by half a texel puts texel zero exactly on the origin.
        const msdfgen::Projection Placement(
            msdfgen::Vector2(1.0, 1.0),
            msdfgen::Vector2(0.5 - OriginX, 0.5 - OriginY));

        const msdfgen::SDFTransformation Transformation(Placement, msdfgen::Range(Range));

        msdfgen::Bitmap<float, 4> Pixels(static_cast<int>(Output.Width), static_cast<int>(Output.Height));

        // Generate without error correction, fix each texel's sign with a non-zero scanline fill, and only then
        // correct the artifacts.
        const msdfgen::MSDFGeneratorConfig Generation(
            true, msdfgen::ErrorCorrectionConfig(msdfgen::ErrorCorrectionConfig::DISABLED));
        msdfgen::generateMTSDF(Pixels, Outline, Transformation, Generation);

        msdfgen::distanceSignCorrection(Pixels, Outline, Placement, msdfgen::FILL_NONZERO);

        msdfgen::MSDFGeneratorConfig Correction(true, msdfgen::ErrorCorrectionConfig(
            msdfgen::ErrorCorrectionConfig::EDGE_PRIORITY,
            msdfgen::ErrorCorrectionConfig::DO_NOT_CHECK_DISTANCE));
        msdfgen::msdfErrorCorrection(Pixels, Outline, Transformation, Correction);

        Output.Texels.Advance(static_cast<UInt>(Output.Width) * Output.Height * 4);

        for (UInt32 Y = 0; Y < Output.Height; ++Y)
        {
            for (UInt32 X = 0; X < Output.Width; ++X)
            {
                const ConstPtr<float> Texel  = Pixels(static_cast<int>(X), static_cast<int>(Y));
                const UInt            Target = (static_cast<UInt>(Y) * Output.Width + X) * 4;

                Output.Texels[Target + 0] = EncodeNormalized<Byte>(Texel[0]);
                Output.Texels[Target + 1] = EncodeNormalized<Byte>(Texel[1]);
                Output.Texels[Target + 2] = EncodeNormalized<Byte>(Texel[2]);
                Output.Texels[Target + 3] = EncodeNormalized<Byte>(Texel[3]);
            }
        }
    }
}
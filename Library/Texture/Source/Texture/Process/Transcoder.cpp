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

#include "Transcoder.hpp"
#include "Texture/Image/Texel.hpp"

// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
// [   CODE   ]
// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

namespace Studio::Texture
{
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    template<typename From, Bool FromSRGB, typename To, Bool ToSRGB>
    static void Process(
        ConstPtr<Byte> Source, UInt32 SourceChannels,
        Ptr<Byte>      Target, UInt32 TargetChannels, UInt32 Texels)
    {
        // A wider target fills the channels the source never carried, leaving alpha opaque.
        for (UInt32 Index = 0; Index < Texels; ++Index)
        {
            Store<To, ToSRGB>(Target, Index, TargetChannels, Load<From, FromSRGB>(Source, Index, SourceChannels));
        }
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    static auto Pick(ConstRef<ZyGraphic::TextureMetadata> Source, ConstRef<ZyGraphic::TextureMetadata> Target)
    {
        // Only eight-bit channels can be sRGB, so that target takes the one slot after the plain storages.
        const UInt32 Slot = Target.IsSRGB ? ZyEnum::Count<Component>() : ZyEnum::Cast(GetComponent(Target));

        // Every target for one source type, in the order the index above walks them.
        const auto Select = []<typename From, Bool FromSRGB = false>(UInt32 Index)
        {
            using Function = void (*)(ConstPtr<Byte>, UInt32, Ptr<Byte>, UInt32, UInt32);

            static constexpr Array<Function, 7> kTable =
            {
                Process<From, FromSRGB, UInt8,  false>,
                Process<From, FromSRGB, SInt8,  false>,
                Process<From, FromSRGB, UInt16, false>,
                Process<From, FromSRGB, SInt16, false>,
                Process<From, FromSRGB, Half,   false>,
                Process<From, FromSRGB, Real32, false>,
                Process<From, FromSRGB, UInt8,  true>,
            };
            return kTable[Index];
        };

        return Source.IsSRGB ? Select.operator()<UInt8, true>(Slot) : Dispatch(GetComponent(Source), Select, Slot);
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Bitmap Transcoder::Transcode(AnyRef<Bitmap> Source, ZyGraphic::TextureFormat Format)
    {
        // Already in the target format, so the bitmap is handed back as it is.
        if (Format == Source.GetFormat())
        {
            return Move(Source);
        }

        const UInt16 Width  = Source.GetWidth();
        const UInt16 Height = Source.GetHeight();
        const UInt8  Levels = Max<UInt8>(Source.GetLevels(), 1);

        Blob Output = Blob::Allocate<Byte>(ZyGraphic::GetLevelOffset(Format, Width, Height, Levels));

        for (UInt8 Level = 0; Level < Levels; ++Level)
        {
            const Bool Converted = Convert(
                Source.GetPixels().GetData() + ZyGraphic::GetLevelOffset(Source.GetFormat(), Width, Height, Level),
                Source.GetFormat(),
                Output.GetData<Byte>()       + ZyGraphic::GetLevelOffset(Format, Width, Height, Level),
                Format,
                ZyGraphic::GetLevelExtent(Width, Level) * ZyGraphic::GetLevelExtent(Height, Level));

            if (!Converted)
            {
                return Bitmap();
            }
        }
        return Bitmap(Format, Width, Height, Levels, Move(Output));
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Bool Transcoder::Convert(
        ConstPtr<Byte>           Source,
        ZyGraphic::TextureFormat From,
        Ptr<Byte>                Target,
        ZyGraphic::TextureFormat To,
        UInt32                   Texels)
    {
        const ZyGraphic::TextureMetadata Origin = ZyGraphic::GetTextureMetadata(From);
        const ZyGraphic::TextureMetadata Result = ZyGraphic::GetTextureMetadata(To);

        if (!IsInterleaved(Result))
        {
            LOG_E("Texture: '{0}' cannot be written as interleaved components", ZyEnum::GetName(To));

            return false;
        }

        if (!IsInterleaved(Origin))
        {
            LOG_E("Texture: '{0}' must be unpacked before it can be converted", ZyEnum::GetName(From));

            return false;
        }

        Pick(Origin, Result)(Source, Origin.Components, Target, Result.Components, Texels);
        return true;
    }
}
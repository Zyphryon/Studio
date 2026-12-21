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

#include "Profile.hpp"

// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
// [   CODE   ]
// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

namespace Studio::Texture
{
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Bool Profile::Extent::Parse(Text Value, Ref<Extent> Output)
    {
        UInt         Cursor = 0;
        const UInt32 Width  = StrExtractNumber<10, UInt32>(Value, Cursor);

        if (Cursor >= Value.GetSize() || (Value[Cursor] != 'x' && Value[Cursor] != 'X'))
        {
            return false;
        }
        ++Cursor;

        const UInt32 Height = StrExtractNumber<10, UInt32>(Value, Cursor);

        if (Cursor != Value.GetSize() || Width == 0 || Height == 0 || Width > 0xFFFF || Height > 0xFFFF)
        {
            return false;
        }

        Output = Extent(static_cast<UInt16>(Width), static_cast<UInt16>(Height));
        return true;
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Profile::Extent Profile::Extent::From(ConstRef<Environment> Environment, Text Name)
    {
        // A switch that is missing or cannot be read keeps the default.
        Extent Result;
        Parse(Environment.GetText(Name, Text::Empty()), Result);

        return Result;
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Profile Profile::From(ConstRef<Environment> Environment)
    {
        return From(Environment, Profile());
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Profile Profile::From(ConstRef<Environment> Environment, ConstRef<Profile> Base)
    {
        Profile Result = Base;
        Result.Format   = Environment.GetEnum<ZyGraphic::TextureFormat>("format", Result.Format);
        Result.Mipmaps  = Environment.GetBool("mipmaps",    Result.Mipmaps);
        Result.Opacity  = Environment.GetBool("transparent", Result.Opacity);
        Result.Cutoff   = Environment.GetNumber<Real32>("cutoff", Result.Cutoff);
        Result.Normal   = Environment.GetBool("normal",     Result.Normal);
        Result.Linear   = Environment.GetBool("linear",     Result.Linear);
        Result.Compress = Environment.GetBool("compressed", Result.Compress);
        Result.Layered  = Environment.GetBool("layered",    Result.Layered);

        // The two divisions differ in unit, a cube counted in faces and an array in texels.
        Extent::Parse(Environment.GetText("cube",  Text::Empty()), Result.Cube);
        Extent::Parse(Environment.GetText("array", Text::Empty()), Result.Slice);

        return Result;
    }
}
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

#include "Baker.hpp"
#include "Texture/Process/Slicer.hpp"

// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
// [   CODE   ]
// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

namespace Studio::Texture
{
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Baker::Baker(Ref<ZyJob::Service> Scheduler)
        : mScheduler { Scheduler }
    {
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Blob Baker::Bake(ConstSpan<Byte> Source, Text Type, ConstRef<Profile> Profile) const
    {
        // A cube and an array are different layouts, so one source cannot be cut into both.
        if (Profile.Cube.IsValid() && Profile.Slice.IsValid())
        {
            LOG_E("Texture: a source is cut either into cube faces or into array slices, not both");

            return Blob();
        }

        Surface Decoded = Importer::Import(Source, Type, Profile);

        if (!Decoded.IsValid())
        {
            return Blob();
        }

        // A source with several slices (a baked array or cube) is already cut, so it cannot be cut again.
        if (Decoded.Slices.GetSize() > 1)
        {
            if (Profile.Cube.IsValid() || Profile.Slice.IsValid())
            {
                LOG_E("Texture: the source already holds {0} slices, so it cannot also be cut along a grid",
                    Decoded.Slices.GetSize());

                return Blob();
            }
            return Exporter::Export(mScheduler, Move(Decoded.Slices), Decoded.Layout, Profile);
        }

        ConstRef<Bitmap> Atlas = Decoded.Slices.GetFront();

        if (Profile.Cube.IsValid())
        {
            Sequence<Bitmap> Faces = Slicer::Slice(Atlas, Slicer::Describe(Profile.Cube.Width, Profile.Cube.Height));

            if (Faces.IsEmpty())
            {
                return Blob();
            }
            return Exporter::Export(mScheduler, Move(Faces), ZyGraphic::TextureLayout::TextureCube, Profile);
        }

        if (Profile.Slice.IsValid())
        {
            Sequence<Bitmap> Slices = Slicer::Slice(Atlas, Slicer::Divide(Atlas, Profile.Slice.Width, Profile.Slice.Height));

            if (Slices.IsEmpty())
            {
                return Blob();
            }
            return Exporter::Export(mScheduler, Move(Slices), ZyGraphic::TextureLayout::Texture2DArray, Profile);
        }

        // A lone slice keeps the layout it was decoded as, so a one-slice array stays an array.
        return Exporter::Export(mScheduler, Move(Decoded.Slices), Profile.GetLayout(Decoded.Layout), Profile);
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Surface Baker::Load(Text Path, ConstRef<Profile> Profile) const
    {
        const Text Type = StrAfterLast(Path, '.');

        if (!Importer::Accepts(Type))
        {
            LOG_E("Texture: '{0}' is not a source format this baker understands", Path);

            return Surface();
        }

        Blob Input;

        if (Filesystem::Read(Path, Input) != Filesystem::Result::Success || Input == nullptr)
        {
            LOG_E("Texture: failed to read '{0}'", Path);

            return Surface();
        }
        return Importer::Import(Input, Type, Profile);
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Blob Baker::Encode(AnyRef<Sequence<Bitmap>> Slices, ZyGraphic::TextureLayout Layout, ConstRef<Profile> Profile) const
    {
        return Exporter::Export(mScheduler, Move(Slices), Layout, Profile);
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Bool Baker::Bake(Text Source, Text Destination, ConstRef<Profile> Profile) const
    {
        // A baked texture can be a source too, so nothing else stops a bake from writing over its own input.
        if (StrEqualCase(Source, Destination))
        {
            LOG_E("Texture: '{0}' is both the source and the destination", Source);

            return false;
        }

        Blob Input;

        if (Filesystem::Read(Source, Input) != Filesystem::Result::Success || Input == nullptr)
        {
            LOG_E("Texture: failed to read '{0}'", Source);

            return false;
        }

        const Blob Output = Bake(Input, StrAfterLast(Source, '.'), Profile);

        if (Output == nullptr || !Store(Destination, Output))
        {
            return false;
        }

        LOG_I("Texture: '{0}' -> '{1}' ({2} bytes)", Source, Destination, Output.GetSize());
        return true;
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Bool Baker::Store(Text Path, ConstSpan<Byte> Bytes)
    {
        Filesystem::Ensure(Path);

        if (Filesystem::Write(Path, Bytes) != Filesystem::Result::Success)
        {
            LOG_E("Texture: failed to write '{0}'", Path);

            return false;
        }
        return true;
    }
}
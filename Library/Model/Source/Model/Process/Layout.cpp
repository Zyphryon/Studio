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

#include "Layout.hpp"

// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
// [   CODE   ]
// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

namespace Studio::Model
{
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Layout::Result Layout::Pack(ConstRef<Scene> Source, ConstSpan<Profile::Channel> Attributes, Bool Packed)
    {
        const UInt Count = Source.Vertices.GetSize();

        if (Packed && Source.Has(Scene::Attribute::Skin) && Source.Joints.GetSize() > kPackedJoints)
        {
            LOG_E("Model: a packed skin names {0} bones at most, and this one has {1}",
                kPackedJoints, Source.Joints.GetSize());

            return Result();
        }

        // An attribute the scene never decoded is left out rather than written as a block of zeroes.
        Sequence<Profile::Channel> Selected;

        for (ConstRef<Profile::Channel> Entry : Attributes)
        {
            const ConstPtr<Scene::Encoding> Storage = Scene::Describe(Entry.Slot, Packed);

            if (Storage && Source.Has(Storage->Source))
            {
                Selected.Append(Entry);
            }
        }

        Result Output;
        Output.Extended = Count > 0xFFFF;

        // Attributes sharing a stream stride over the record they form, and each stream lands after the last.
        UInt32 Cursor = 0;

        for (UInt Group = 0; Group <= 0xFF; ++Group)
        {
            UInt32 Record = 0;

            for (ConstRef<Profile::Channel> Entry : Selected)
            {
                Record += Entry.Group == Group ? Scene::Describe(Entry.Slot, Packed)->Size : 0;
            }

            if (Record == 0)
            {
                continue;
            }

            UInt32 Field = 0;

            for (ConstRef<Profile::Channel> Entry : Selected)
            {
                if (Entry.Group != Group)
                {
                    continue;
                }

                const ConstPtr<Scene::Encoding> Storage = Scene::Describe(Entry.Slot, Packed);

                Ref<Binding> Placed = Output.Bindings.Append();
                Placed.Slot   = Entry.Slot;
                Placed.Format = Storage->Format;
                Placed.Stride = static_cast<UInt16>(Record);
                Placed.Offset = Cursor + Field;

                Field += Storage->Size;
            }

            Cursor += Record * static_cast<UInt32>(Count);
            ++Output.Streams;
        }

        if (Output.Bindings.IsEmpty())
        {
            LOG_E("Model: none of the requested attributes survived the scene");

            return Result();
        }

        Output.Vertices = Blob::Allocate<Byte>(Cursor);

        for (ConstRef<Binding> Entry : Output.Bindings)
        {
            const Ptr<Byte> Block = Output.Vertices.GetData<Byte>() + Entry.Offset;

            for (UInt Index = 0; Index < Count; ++Index)
            {
                Write(Source.Vertices[Index], Entry.Slot, Packed, Block + Index * Entry.Stride);
            }
        }

        if (Output.Extended)
        {
            Output.Indices = Blob::Allocate<UInt32>(Source.Indices.GetSize());
            Output.Indices.Copy<UInt32>(Source.Indices.GetData(), Source.Indices.GetSize() * sizeof(UInt32));
        }
        else
        {
            Output.Indices = Blob::Allocate<UInt16>(Source.Indices.GetSize());

            for (UInt Index = 0; Index < Source.Indices.GetSize(); ++Index)
            {
                Output.Indices.GetData<UInt16>()[Index] = static_cast<UInt16>(Source.Indices[Index]);
            }
        }
        return Output;
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    void Layout::Write(ConstRef<Scene::Vertex> Vertex, ZyGraphic::VertexSlot Slot, Bool Packed, Ptr<Byte> Target)
    {
        const Ptr<Real32> Real  = reinterpret_cast<Ptr<Real32>>(Target);
        const Ptr<UInt16> Half  = reinterpret_cast<Ptr<UInt16>>(Target);
        const Ptr<SInt16> Short = reinterpret_cast<Ptr<SInt16>>(Target);

        // A packed component is rounded to the nearest of the 32767 steps a signed 16-bit unit holds each side of zero.
        const auto Snap = [](Real32 Value)
        {
            return static_cast<SInt16>(Round(Clamp(Value, -1.0f, 1.0f) * 32767.0f));
        };

        switch (Slot)
        {
        case ZyGraphic::VertexSlot::Position:
            Real[0] = Vertex.Position.GetX();
            Real[1] = Vertex.Position.GetY();
            Real[2] = Vertex.Position.GetZ();
            break;
        case ZyGraphic::VertexSlot::Normal:
            if (Packed)
            {
                // A normal has no fourth component, so the slot rides there as the whole number it is.
                Short[0] = Snap(Vertex.Normal.GetX());
                Short[1] = Snap(Vertex.Normal.GetY());
                Short[2] = Snap(Vertex.Normal.GetZ());
                Short[3] = static_cast<SInt16>(Vertex.Slot);
            }
            else
            {
                Real[0] = Vertex.Normal.GetX();
                Real[1] = Vertex.Normal.GetY();
                Real[2] = Vertex.Normal.GetZ();
            }
            break;
        case ZyGraphic::VertexSlot::Tangent:
            if (Packed)
            {
                Short[0] = Snap(Vertex.Tangent.GetX());
                Short[1] = Snap(Vertex.Tangent.GetY());
                Short[2] = Snap(Vertex.Tangent.GetZ());
                Short[3] = Snap(Vertex.Handedness);
            }
            else
            {
                Real[0] = Vertex.Tangent.GetX();
                Real[1] = Vertex.Tangent.GetY();
                Real[2] = Vertex.Tangent.GetZ();
                Real[3] = Vertex.Handedness;
            }
            break;
        case ZyGraphic::VertexSlot::TexCoord0:
            Real[0] = Vertex.TexCoord0.GetX();
            Real[1] = Vertex.TexCoord0.GetY();
            break;
        case ZyGraphic::VertexSlot::TexCoord1:
            Real[0] = Vertex.TexCoord1.GetX();
            Real[1] = Vertex.TexCoord1.GetY();
            break;
        case ZyGraphic::VertexSlot::Color0:
            Target[0] = Vertex.Color.GetRed();
            Target[1] = Vertex.Color.GetGreen();
            Target[2] = Vertex.Color.GetBlue();
            Target[3] = Vertex.Color.GetAlpha();
            break;
        case ZyGraphic::VertexSlot::BlendIndices:
            for (UInt Influence = 0; Influence < Scene::kInfluences; ++Influence)
            {
                if (Packed)
                {
                    Target[Influence] = static_cast<Byte>(Vertex.Joints[Influence]);
                }
                else
                {
                    Half[Influence] = Vertex.Joints[Influence];
                }
            }
            break;
        case ZyGraphic::VertexSlot::BlendWeights:
        {
            // Rounding each weight on its own can leave the four a step off one, which the heaviest absorbs.
            const SInt32 Whole = (Packed ? 255 : 65535);

            Array<SInt32, Scene::kInfluences> Steps;
            SInt32                            Total    = 0;
            UInt                              Heaviest = 0;

            for (UInt Influence = 0; Influence < Scene::kInfluences; ++Influence)
            {
                Steps[Influence] = static_cast<SInt32>(Clamp(Vertex.Weights[Influence], 0.0f, 1.0f) * Whole + 0.5f);
                Total           += Steps[Influence];
                Heaviest         = Vertex.Weights[Influence] > Vertex.Weights[Heaviest] ? Influence : Heaviest;
            }

            if (Total > 0)
            {
                Steps[Heaviest] = Clamp(Steps[Heaviest] + Whole - Total, 0, Whole);
            }

            for (UInt Influence = 0; Influence < Scene::kInfluences; ++Influence)
            {
                if (Packed)
                {
                    Target[Influence] = static_cast<Byte>(Steps[Influence]);
                }
                else
                {
                    Half[Influence] = static_cast<UInt16>(Steps[Influence]);
                }
            }
            break;
        }
        default:
            break;
        }
    }
}
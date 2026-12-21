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

namespace Studio::Model
{
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Bool Profile::Wants(ZyGraphic::VertexSlot Slot) const
    {
        return Attributes.Contains([Slot](ConstRef<Channel> Entry)
        {
            return Entry.Slot == Slot;
        });
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Sequence<Profile::Channel> Profile::Standard()
    {
        // One stream holding everything, since a mesh drawn whole reads all of a vertex at once.
        Sequence<Channel> Result;
        Result.Append(ZyGraphic::VertexSlot::Position,     0);
        Result.Append(ZyGraphic::VertexSlot::Normal,       0);
        Result.Append(ZyGraphic::VertexSlot::Tangent,      0);
        Result.Append(ZyGraphic::VertexSlot::TexCoord0,    0);
        Result.Append(ZyGraphic::VertexSlot::Color0,       0);
        Result.Append(ZyGraphic::VertexSlot::BlendIndices, 0);
        Result.Append(ZyGraphic::VertexSlot::BlendWeights, 0);
        return Result;
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Sequence<Profile::Detail> Profile::StandardDetail()
    {
        // Triangles follow area and area the square of the coverage, so a quarter of them per halving keeps pace.
        Sequence<Detail> Result;
        Result.Append(1.00f,  0.03f,   0.02f);
        Result.Append(0.25f,  0.015f,  0.005f);
        Result.Append(0.06f,  0.0075f, 0.015f);
        Result.Append(0.015f, 0.00f,   0.05f);
        return Result;
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Bool Profile::Parse(Text Description, Ref<Sequence<Channel>> Output)
    {
        Sequence<Channel> Parsed;

        UInt8 Group  = 0;
        Bool  Shared = false;
        UInt  Cursor = 0;

        while (Cursor < Description.GetSize())
        {
            const Char Symbol = Description[Cursor];

            if (Symbol == ' ' || Symbol == ',')
            {
                ++Cursor;
                continue;
            }

            if (Symbol == '[' || Symbol == ']')
            {
                if (Shared == (Symbol == '['))
                {
                    LOG_E("Model: the attribute list opens or closes a stream out of turn");

                    return false;
                }

                // A bracketed run takes one number between its names, and closing it moves the counter on.
                Shared = Symbol == '[';
                Group += Shared ? 0 : 1;
                ++Cursor;
                continue;
            }

            const UInt Start = Cursor;

            while (Cursor < Description.GetSize() && StrFind(Text(" ,[]"), Description[Cursor]) < 0)
            {
                ++Cursor;
            }

            const Text                  Name = Description.Slice(Start, Cursor - Start);
            const ZyGraphic::VertexSlot Slot = ZyEnum::Cast(Name, ZyGraphic::VertexSlot::None);

            if (Slot == ZyGraphic::VertexSlot::None || Scene::Describe(Slot, false) == nullptr)
            {
                LOG_E("Model: '{0}' is not an attribute this baker can write", Name);

                return false;
            }

            const Bool Repeated = Parsed.Contains([Slot](ConstRef<Channel> Entry)
            {
                return Entry.Slot == Slot;
            });

            if (Repeated)
            {
                LOG_E("Model: '{0}' is named more than once", Name);

                return false;
            }

            Parsed.Append(Slot, Group);
            Group += Shared ? 0 : 1;
        }

        if (Shared)
        {
            LOG_E("Model: the attribute list opens a stream it never closes");

            return false;
        }

        const Bool Placed = Parsed.Contains([](ConstRef<Channel> Entry)
        {
            return Entry.Slot == ZyGraphic::VertexSlot::Position;
        });

        if (!Placed)
        {
            LOG_E("Model: the attribute list has to name 'Position', since nothing draws without it");

            return false;
        }

        Output = Move(Parsed);
        return true;
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Bool Profile::From(ConstRef<Environment> Environment, Ref<Profile> Output)
    {
        Profile Result;
        Result.Scale    = Environment.GetNumber<Real32>("scale", Result.Scale);
        Result.Units    = Environment.GetNumber<Real32>("units", Result.Units);
        Result.Rate     = Environment.GetNumber<Real32>("rate",  Result.Rate);
        Result.Normals  = Environment.GetBool("normals",          Result.Normals);
        Result.Tangents = Environment.GetBool("tangents",         Result.Tangents);
        Result.Rig      = Environment.GetBool("rig",              Result.Rig);
        Result.Packed   = Environment.GetBool("packed",           Result.Packed);
        Result.Blend    = Environment.GetEnum<Interpolation>("interpolation", Result.Blend);
        Result.Library  = Environment.GetText("library",          Text::Empty());
        Result.Mount    = Environment.GetText("mount",            Text::Empty());

        if (Result.Library.IsEmpty() != Result.Mount.IsEmpty())
        {
            LOG_E("Model: '--library' and '--mount' go together, one being the folder and the other its address");

            return false;
        }

        const auto List = [&Environment](Text Name, Ref<Sequence<Str>> Names)
        {
            StrSplit(Environment.GetText(Name, Text::Empty()), ',', [&Names](Text Value)
            {
                if (const Text Entry = StrTrim(Value); !Entry.IsEmpty())
                {
                    Names.Append(Entry);
                }
            });
        };

        List("once", Result.Once);
        List("fold", Result.Fold);
        List("cast", Result.Cast);

        if (const Text Description = Environment.GetText("attributes", Text::Empty()); !Description.IsEmpty())
        {
            if (!Parse(Description, Result.Attributes))
            {
                return false;
            }
        }

        // The geometry unreduced always stays, and the coarsest level kept is drawn down to any size.
        const UInt Reduced = Environment.GetNumber<UInt>("lod", Result.Details.GetSize() - 1);

        if (Reduced >= Result.Details.GetSize())
        {
            LOG_E("Model: '--lod' goes from 0 to {0}, which {1} is not", Result.Details.GetSize() - 1, Reduced);

            return false;
        }

        while (Result.Details.GetSize() > Reduced + 1)
        {
            Result.Details.RemoveLast();
        }

        // An asset may name where its own levels take over, finest first, in place of the stock thresholds.
        UInt Level = 0;

        StrSplit(Environment.GetText("coverage", Text::Empty()), ',', [&Result, &Level](Text Value)
        {
            UInt Cursor = 0;

            if (const Text Entry = StrTrim(Value); !Entry.IsEmpty() && Level < Result.Details.GetSize())
            {
                Result.Details[Level++].Coverage = StrExtractNumber<Real32>(Entry, Cursor);
            }
        });

        Result.Details[Reduced].Coverage = 0.0f;

        Result.Drift   = Environment.GetNumber<Real32>("drift", Level > 0 ? 0.0f : Result.Drift);
        Result.Density = Environment.GetNumber<Real32>("density", Result.Density);

        Output = Move(Result);
        return true;
    }
}
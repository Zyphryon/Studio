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

#include "Indexer.hpp"
#include <meshoptimizer.h>

// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
// [   CODE   ]
// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

namespace Studio::Model
{
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    void Indexer::Fold(Ref<Scene> Source)
    {
        ConstSpan<Scene::Material> Materials = Source.Materials;

        // A material joins the first run that holds its like and has room, or else leads a run of its own.
        Sequence<UInt32> Leads;
        Sequence<UInt32> Sizes;
        Sequence<UInt32> Runs;

        for (UInt32 Index = 0; Index < Materials.GetSize(); ++Index)
        {
            ConstRef<Scene::Material> Material = Materials[Index];

            UInt32 Run = 0;

            for (; Run < Leads.GetSize(); ++Run)
            {
                ConstRef<Scene::Material> Lead = Materials[Leads[Run]];

                // Plain folds with plain alone, so the casters of a run are gathered whole or kept whole.
                const Bool Alike = Lead.Common == Material.Common && Lead.Plain == Material.Plain;

                if (Alike && !Lead.Common.IsEmpty() && Sizes[Run] < kFold)
                {
                    break;
                }
            }

            if (Run == Leads.GetSize())
            {
                Leads.Append(Index);
                Sizes.Append(0);
            }
            Runs.Append(Run);
            ++Sizes[Run];
        }

        // The table is laid run after run from each lead, and the indices follow it, so a run is one surface.
        Sequence<Scene::Material> Table;
        Sequence<Scene::Surface>  Surfaces;
        Sequence<UInt32>          Indices;
        Indices.Reserve(Source.Indices.GetSize());

        for (UInt32 Run = 0; Run < Leads.GetSize(); ++Run)
        {
            Ref<Scene::Surface> Folded = Surfaces.Append(
                static_cast<UInt32>(Indices.GetSize()), 0, static_cast<UInt8>(Table.GetSize()));

            for (UInt32 Index = Leads[Run]; Index < Materials.GetSize(); ++Index)
            {
                if (Runs[Index] != Run)
                {
                    continue;
                }

                // A vertex is told how far its material lies from the lead, while each corner is still its own vertex.
                const UInt32 Slot = static_cast<UInt32>(Table.GetSize()) - Folded.Material;

                for (ConstRef<Scene::Surface> Surface : Source.Surfaces)
                {
                    for (UInt32 Corner = 0; Surface.Material == Index && Corner < Surface.Count; ++Corner)
                    {
                        const UInt32 Vertex = Source.Indices[Surface.Offset + Corner];

                        Source.Vertices[Vertex].Slot = Slot;
                        Indices.Append(Vertex);
                    }
                }
                Table.Append(Materials[Index]);
            }
            Folded.Count = static_cast<UInt32>(Indices.GetSize()) - Folded.Offset;
        }

        Source.Materials = Move(Table);
        Source.Surfaces  = Move(Surfaces);
        Source.Indices   = Move(Indices);
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    void Indexer::Unify(Ref<Scene> Source)
    {
        const UInt Corners = Source.Vertices.GetSize();

        // Welded within a run alone, so a reduced triangle's run is that of any of its vertices.
        Sequence<UInt32> Owners;
        Owners.Fill(0, Corners);

        for (ConstRef<Scene::Surface> Surface : Source.Surfaces)
        {
            for (UInt32 Index = Surface.Offset; Index < Surface.Offset + Surface.Count; ++Index)
            {
                Owners[Source.Indices[Index]] = Surface.Material;
            }
        }

        const Array Streams(
            meshopt_Stream { Source.Vertices.GetData(), sizeof(Scene::Vertex), sizeof(Scene::Vertex) },
            meshopt_Stream { Owners.GetData(), sizeof(UInt32), sizeof(UInt32) });

        // A triangle that repeats another corner for corner draws it twice, and one with two alike draws nothing.
        const UInt Kept = meshopt_filterIndexBufferMulti(
            Source.Indices.GetData(),
            Source.Indices.GetData(),
            Source.Indices.GetSize(),
            Corners,
            Streams.GetData(),
            Streams.GetSize());

        if (Kept < Source.Indices.GetSize())
        {
            Source.Indices.Remove(Kept, Source.Indices.GetSize() - Kept);
        }

        // The triangles left of a run still lie together and in order, so each is counted off again.
        UInt32 Offset = 0;

        for (Ref<Scene::Surface> Surface : Source.Surfaces)
        {
            Surface.Offset = Offset;

            while (Offset < Kept && Owners[Source.Indices[Offset]] == Surface.Material)
            {
                Offset += 3;
            }
            Surface.Count = Offset - Surface.Offset;
        }

        // A run left with no triangle is left out, as a level leaves out one its reduction emptied.
        Source.Surfaces.RemoveSomeIf([](ConstRef<Scene::Surface> Surface)
        {
            return Surface.Count == 0;
        });

        // Corners no triangle is left to name are given no vertex, so they fall out of the weld.
        Sequence<UInt32> Remap;
        Remap.Resize(Corners);

        const UInt Unique = meshopt_generateVertexRemapMulti(
            Remap.GetData(),
            Source.Indices.GetData(),
            Source.Indices.GetSize(),
            Corners,
            Streams.GetData(),
            Streams.GetSize());

        Sequence<Scene::Vertex> Welded;
        Welded.Resize(Unique);

        meshopt_remapVertexBuffer(
            Welded.GetData(),
            Source.Vertices.GetData(),
            Corners,
            sizeof(Scene::Vertex),
            Remap.GetData());

        meshopt_remapIndexBuffer(
            Source.Indices.GetData(),
            Source.Indices.GetData(),
            Source.Indices.GetSize(),
            Remap.GetData());

        Source.Vertices = Move(Welded);
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    void Indexer::Shadow(Ref<Scene> Source, Span<Simplifier::Level> Levels)
    {
        const UInt              Count = Source.Vertices.GetSize();
        ConstRef<Scene::Vertex> First = Source.Vertices[0];

        // A shadow reads where a vertex is, where its cutout is sampled, which bones bend it and the slot it draws by.
        const Array Streams(
            meshopt_Stream { AddressOf(First.Position),  sizeof(First.Position),  sizeof(Scene::Vertex) },
            meshopt_Stream { AddressOf(First.TexCoord0), sizeof(First.TexCoord0), sizeof(Scene::Vertex) },
            meshopt_Stream { AddressOf(First.Joints),    sizeof(First.Joints),    sizeof(Scene::Vertex) },
            meshopt_Stream { AddressOf(First.Weights),   sizeof(First.Weights),   sizeof(Scene::Vertex) },
            meshopt_Stream { AddressOf(First.Slot),      sizeof(First.Slot),      sizeof(Scene::Vertex) });

        for (Ref<Simplifier::Level> Level : Levels)
        {
            // A level with no casters reduced for it casts what it draws, which it goes on drawing as it is.
            const Bool                         Own   = Level.Casters.IsEmpty();
            ConstRef<Sequence<Scene::Surface>> Drawn = Own ? Level.Surfaces : Level.Casters;

            Sequence<UInt32>         Welded;
            Sequence<Scene::Surface> Runs;
            Bool                     Gathered = false;

            // The casters of plain materials are gathered into the run of the first, and every other keeps its own.
            for (UInt Index = 0; Index < Drawn.GetSize(); ++Index)
            {
                const Bool Plain = Source.Materials[Drawn[Index].Material].Plain;

                if (Plain && Exchange(Gathered, true))
                {
                    continue;
                }

                Ref<Scene::Surface> Run = Runs.Append(static_cast<UInt32>(Welded.GetSize()), 0, Drawn[Index].Material);

                for (UInt Other = Index; Other < Drawn.GetSize(); ++Other)
                {
                    ConstRef<Scene::Surface> Part = Drawn[Other];

                    if (Other == Index || (Plain && Source.Materials[Part.Material].Plain))
                    {
                        Welded.Append(ConstSpan<UInt32>(Source.Indices.GetData() + Part.Offset, Part.Count));
                    }
                }
                Run.Count = static_cast<UInt32>(Welded.GetSize()) - Run.Offset;
            }

            // The runs are welded as one, so a corner may share another run's vertex.
            meshopt_generateShadowIndexBufferMulti(
                Welded.GetData(), Welded.GetData(), Welded.GetSize(), Count, Streams.GetData(), Streams.GetSize());

            // Casters that come out index for index what the level draws add nothing, so the level keeps none.
            Bool Same = Own && Runs.GetSize() == Drawn.GetSize();

            for (UInt Index = 0; Same && Index < Runs.GetSize(); ++Index)
            {
                const ConstPtr<UInt32> Cast = Welded.GetData() + Runs[Index].Offset;

                Same = Compare(Cast, Source.Indices.GetData() + Drawn[Index].Offset, Runs[Index].Count);
            }

            if (Same)
            {
                continue;
            }

            // A copy lands at the end of the indices, and casters reduced for the level are welded where they lie.
            const UInt32 Base = Own ? static_cast<UInt32>(Source.Indices.GetSize()) : Drawn.GetFront().Offset;

            Source.Indices.Expand(Base + Welded.GetSize());
            Copy(Source.Indices.GetData() + Base, Welded.GetSize(), Welded.GetData());

            for (Ref<Scene::Surface> Run : Runs)
            {
                Run.Offset += Base;
            }
            Level.Casters = Move(Runs);
        }
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    void Indexer::Optimize(Ref<ZyJob::Service> Scheduler, Ref<Scene> Source, ConstSpan<Simplifier::Level> Levels)
    {
        const UInt             Count     = Source.Vertices.GetSize();
        const ConstPtr<Real32> Positions = reinterpret_cast<ConstPtr<Real32>>(Source.Vertices.GetData());

        Sequence<Scene::Surface> Runs;

        for (ConstRef<Simplifier::Level> Level : Levels)
        {
            Runs.Append(Level.Surfaces);
            Runs.Append(Level.Casters);
        }

        // The library reads a front as wound the other way, so a run is turned over for it and turned back after.
        const auto Turn = [](Ptr<UInt32> Run, UInt32 Size)
        {
            for (UInt32 Corner = 0; Corner < Size; Corner += 3)
            {
                Swap(Run[Corner + 1], Run[Corner + 2]);
            }
        };

        // Every run is a draw of its own over indices no other run holds, so each is ordered apart.
        Scheduler.Parallel(ZyJob::Lane::Compute, static_cast<UInt32>(Runs.GetSize()), [&](UInt32 Start, UInt32 End)
        {
            for (UInt32 Index = Start; Index < End; ++Index)
            {
                const Ptr<UInt32> Run  = Source.Indices.GetData() + Runs[Index].Offset;
                const UInt32      Size = Runs[Index].Count;

                meshopt_optimizeVertexCache(Run, Run, Size, Count);

                // Its clusters are then drawn front to back, at little cost to the cache, so less is shaded twice.
                Turn(Run, Size);
                meshopt_optimizeOverdraw(Run, Run, Size, Positions, Count, sizeof(Scene::Vertex), kCache);
                Turn(Run, Size);
            }
        });

        // Numbered from the coarsest level up, so a coarse level reads a short range at the head of the vertices.
        Sequence<UInt32> Coarsest;
        Coarsest.Reserve(Source.Indices.GetSize());

        for (UInt Index = Runs.GetSize(); Index > 0; --Index)
        {
            Coarsest.Append(ConstSpan(Source.Indices.GetData() + Runs[Index - 1].Offset, Runs[Index - 1].Count));
        }

        Sequence<UInt32> Remap;
        Remap.Resize(Count);

        const UInt Used = meshopt_optimizeVertexFetchRemap(
            Remap.GetData(),
            Coarsest.GetData(),
            Coarsest.GetSize(),
            Count);

        Sequence<Scene::Vertex> Ordered;
        Ordered.Resize(Used);

        meshopt_remapVertexBuffer(
            Ordered.GetData(),
            Source.Vertices.GetData(),
            Count,
            sizeof(Scene::Vertex),
            Remap.GetData());

        meshopt_remapIndexBuffer(
            Source.Indices.GetData(),
            Source.Indices.GetData(),
            Source.Indices.GetSize(),
            Remap.GetData());

        Source.Vertices = Move(Ordered);
    }
}
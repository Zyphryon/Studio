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
#include "Model/Process/Indexer.hpp"
#include "Model/Process/Tangent.hpp"
#include <Zyphryon.Math/Motion/Playback.hpp>

// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
// [   CODE   ]
// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

namespace Studio::Model
{
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Baker::Baker(Ref<ZyJob::Service> Scheduler)
        : mScheduler { Scheduler }
    {
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Baker::Bundle Baker::Bake(ConstSpan<Byte> Source, Text Type, Text Name, ConstRef<Profile> Profile) const
    {
        if (Profile.Scale <= 0.0f || Profile.Units < 0.0f || Profile.Rate <= 0.0f)
        {
            LOG_E("Model: the scale and the rate have to be positive and the unit target cannot be negative");

            return Bundle();
        }

        Scene Decoded = Importer::Import(mScheduler, Source, Type, Profile);

        if (Decoded.Vertices.IsEmpty() || Decoded.Indices.IsEmpty())
        {
            LOG_E("Model: the scene carries no drawable geometry");

            return Bundle();
        }

        // An infinity or a NaN would poison the bounds the engine culls against, and either minus itself is a NaN.
        for (ConstRef<Scene::Vertex> Vertex : Decoded.Vertices)
        {
            const Vector3 Spread = Vertex.Position - Vertex.Position;

            if (IsNaN(Spread.GetX()) || IsNaN(Spread.GetY()) || IsNaN(Spread.GetZ()))
            {
                LOG_E("Model: the scene carries a position that is not a finite number");

                return Bundle();
            }
        }

        // A fold tells a vertex its slot in the fourth component of a packed normal, the one place it has room.
        if (!Profile.Fold.IsEmpty() && !(Profile.Packed && Decoded.Has(Scene::Attribute::Normal)))
        {
            LOG_E("Model: '--fold' writes into a packed normal, so it needs '--packed' and a 'Normal' attribute");

            return Bundle();
        }

        Resolve(Decoded, Profile);

        const UInt Corners = Decoded.Vertices.GetSize();
        const UInt Faces   = Decoded.Indices.GetSize() / 3;

        // Folded ahead of the weld, which keys on the run of a vertex and on the slot the fold writes into it.
        if (!Profile.Fold.IsEmpty())
        {
            Indexer::Fold(Decoded);
        }

        // Built ahead of the weld too, which keeps the corners of a vertex apart where their frames disagree.
        if (Profile.Tangents && Profile.Wants(ZyGraphic::VertexSlot::Tangent))
        {
            Tangent::Generate(Decoded);
        }

        Indexer::Unify(Decoded);

        const UInt Triangles = Decoded.Indices.GetSize() / 3;

        // The weld drops repeated and collapsed triangles, which may be all the scene carries.
        if (Triangles == 0)
        {
            LOG_E("Model: every triangle of the scene repeats another or has two corners alike");

            return Bundle();
        }

        Sequence<Simplifier::Level> Levels = Simplifier::Generate(
            mScheduler, Decoded, Profile.Details, Profile.Drift);

        Indexer::Shadow(Decoded, Levels);
        Indexer::Optimize(mScheduler, Decoded, Levels);

        const Layout::Result Packed = Layout::Pack(Decoded, Profile.Attributes, Profile.Packed);

        if (Packed.Vertices == nullptr)
        {
            return Bundle();
        }

        LOG_I("Model: {0} vertices from {1} corners, {2} triangles, {3} materials, {4} attributes in {5} streams",
            Decoded.Vertices.GetSize(),
            Corners, Triangles,
            Decoded.Materials.GetSize(),
            Packed.Bindings.GetSize(),
            Packed.Streams);

        if (Triangles < Faces)
        {
            LOG_I("Model:     left out {0} triangles that repeat another or have two corners alike", Faces - Triangles);
        }

        for (UInt Index = 0; Index < Levels.GetSize(); ++Index)
        {
            UInt Count = 0;
            UInt Cast  = 0;

            for (ConstRef<Scene::Surface> Surface : Levels[Index].Surfaces)
            {
                Count += Surface.Count / 3;
            }

            for (ConstRef<Scene::Surface> Surface : Levels[Index].Casters)
            {
                Cast += Surface.Count / 3;
            }

            LOG_I("Model:     level {0} keeps {1} triangles ({2}%) above {3}% coverage, and casts {4}",
                Index,
                Count,
                Count * 100 / Triangles,
                static_cast<UInt>(Levels[Index].Coverage * 100.0f),
                Cast > 0 ? Cast : Count);

            // A mesh asked for levels whose coarsest still draws most of it is one the reduction could not get past.
            const Bool Last = Profile.Details.GetSize() > 1 && Index + 1 == Levels.GetSize();

            if (Last && Triangles > kFew && Count * kPart > Triangles)
            {
                LOG_W("Model: its levels stall at {0} of {1} triangles, held by its seams and loose parts",
                    Count, Triangles);
            }
        }

        const Box Extent = Decoded.GetBounds();

        // A mesh with more triangles than the pixels of its widest side is finer than anyone sees.
        const Vector3 Size   = Extent.GetSize() * Profile.Density;
        const Real32  Pixels = Max(Size.GetX() * Size.GetY(), Size.GetY() * Size.GetZ(), Size.GetZ() * Size.GetX());

        if (Profile.Density > 0.0f && static_cast<Real32>(Triangles) > Pixels)
        {
            LOG_W("Model: its {0} triangles are more than the {1} pixels it covers at {2} a unit",
                Triangles, static_cast<UInt>(Pixels), Profile.Density);
        }

        Bundle Result;
        Result.Mesh = Exporter::ExportMesh(Packed, Extent, Levels);

        if (Result.Mesh == nullptr)
        {
            return Bundle();
        }

        Str           Skeleton;
        Sequence<Str> Clips;

        if (!Decoded.Joints.IsEmpty())
        {
            Result.Skeleton = Exporter::ExportSkeleton(Decoded.Joints);

            if (Result.Skeleton == nullptr)
            {
                return Bundle();
            }

            Skeleton = Str::Print("{0}.{1}", Name, Exporter::kSkeletonOutput);

            // A clip is bounded by every pose it takes, so a limb swung past the resting mesh is never culled early.
            const Sequence<Real32> Reaches = Measure(Decoded);

            for (ConstRef<Scene::Clip> Clip : Decoded.Clips)
            {
                Ref<Bundle::Motion> Motion = Result.Clips.Append();
                Motion.Name = Sanitize(Clip.Name, "Clip");

                // Takes the cleaning brings to one name would write over each other's file, so a later one is numbered.
                if (Clips.Contains(Motion.Name))
                {
                    Motion.Name = Str::Print("{0}_{1}", Motion.Name, Clips.GetSize());
                }
                Motion.Data = Exporter::ExportAnimation(Clip, Decoded.Joints, Enclose(Clip, Decoded.Joints, Reaches));
                Clips.Append(Motion.Name);
            }

            for (ConstRef<Str> Once : Profile.Once)
            {
                if (!Clips.Contains(Once))
                {
                    LOG_W("Model: '--once' names '{0}', which no clip of the scene is called", Once);
                }
            }

            LOG_I("Model: {0} bones, {1} clips at {2} Hz, blended {3}",
                Decoded.Joints.GetSize(),
                Decoded.Clips.GetSize(),
                Profile.Rate,
                ZyEnum::GetName(Profile.Blend));
        }

        // The manifest names everything by file name alone, since the engine resolves it next to the manifest.
        Result.Manifest = Exporter::ExportModel(
            Str::Print("{0}.{1}", Name, Exporter::kMeshOutput), Skeleton, Decoded.Materials, Clips, Profile.Once);
        return Result;
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Bool Baker::Bake(Text Source, Text Destination, ConstRef<Profile> Profile) const
    {
        Blob Input;

        if (Filesystem::Read(Source, Input) != Filesystem::Result::Success || Input == nullptr)
        {
            LOG_E("Model: failed to read '{0}'", Source);

            return false;
        }

        // Every file lands beside the manifest under its name, which is how the manifest refers to them.
        const SInt Slash = Max(StrFindLast(Destination, '/'), StrFindLast(Destination, '\\'));
        const SInt Dot   = StrFindLast(Destination, '.');
        const Text Stem  = Dot > Slash ? Destination.Slice(0, static_cast<UInt>(Dot)) : Destination;
        const Text Name  = Stem.Slice(static_cast<UInt>(Slash + 1));

        const Bundle Output = Bake(Input, StrAfterLast(Source, '.'), Name, Profile);

        if (Output.Mesh == nullptr)
        {
            return false;
        }

        const auto Store = [Source](Text Path, ConstSpan<Byte> Bytes)
        {
            Filesystem::Ensure(Path);

            if (Filesystem::Write(Path, Bytes) != Filesystem::Result::Success)
            {
                LOG_E("Model: failed to write '{0}'", Path);

                return false;
            }

            LOG_I("Model: '{0}' -> '{1}' ({2} bytes)", Source, Path, Bytes.GetSize());
            return true;
        };

        if (!Store(Str::Print("{0}.{1}", Stem, Exporter::kMeshOutput), Output.Mesh))
        {
            return false;
        }

        const Str Skeleton = Str::Print("{0}.{1}", Stem, Exporter::kSkeletonOutput);

        if (Output.Skeleton != nullptr && !Store(Skeleton, Output.Skeleton))
        {
            return false;
        }

        // Named after the clip as well as the model, so several clips do not write over one another.
        for (ConstRef<Bundle::Motion> Clip : Output.Clips)
        {
            if (!Store(Str::Print("{0}.{1}.{2}", Stem, Clip.Name, Exporter::kAnimationOutput), Clip.Data))
            {
                return false;
            }
        }

        // A manifest baked over keeps its graph and each clip's rate and mirrored repeat, which no scene states.
        Str Manifest = Output.Manifest;

        if (Blob Before; Filesystem::Read(Destination, Before) == Filesystem::Result::Success && Before != nullptr)
        {
            JsonValue Kept;
            JsonValue Fresh;
            JsonError Error;

            Bool Parsed = JsonDocument::Parse(Text(Before.GetData<Char>(), Before.GetSize()), Kept, Error);
            
            Parsed = Parsed && Kept.IsObject() && JsonDocument::Parse(Manifest, Fresh, Error);

            if (Parsed)
            {
                const JsonObject Past(Kept);
                const JsonArray  Clips = JsonObject(Fresh).GetArray("Clips");
                const JsonArray  Older = Past.GetArray("Clips");

                if (const ConstPtr<JsonValue> Graph = Past.GetValue("Graph"))
                {
                    Fresh.GetObject().FindOrInsert("Graph") = * Graph;
                }

                for (UInt Index = 0; Index < Clips.GetSize(); ++Index)
                {
                    JsonObject Clip = Clips.GetObject(Index);

                    for (UInt Other = 0; Other < Older.GetSize(); ++Other)
                    {
                        const JsonObject Old = Older.GetObject(Other);

                        if (Old.GetString("Name") != Clip.GetString("Name"))
                        {
                            continue;
                        }

                        if (Old.Contains("Rate"))
                        {
                            Clip.SetNumber("Rate", Old.GetNumber<Real64>("Rate", 1.0));
                        }

                        if (Old.GetEnum("Repeat", Repeat::Loop) == Repeat::Mirror)
                        {
                            Clip.SetEnum("Repeat", Repeat::Mirror);
                        }
                    }
                }
                Manifest = JsonDocument::Dump(Fresh, "    ");
            }
        }

        // Written last, since it is the file the engine loads and the one that names all the others.
        return Store(Destination, ConstSpan(reinterpret_cast<ConstPtr<Byte>>(Manifest.GetData()), Manifest.GetSize()));
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Str Baker::Sanitize(Text Value, Text Fallback)
    {
        // FBX qualifies a take as 'Rig|Action', and these are the characters a path forbids or reads as its own.
        Str Result;

        for (UInt Index = 0; Index < Value.GetSize(); ++Index)
        {
            const Char Letter = Value[Index];
            Result.Append(Letter == ' ' || StrFind(Text("/\\:|<>\"?*"), Letter) >= 0 ? '_' : Letter);
        }
        return Result.IsEmpty() ? Str(Fallback) : Result;
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    void Baker::Resolve(Ref<Scene> Decoded, ConstRef<Profile> Profile)
    {
        for (Ref<Scene::Material> Material : Decoded.Materials)
        {
            JsonValue Definition = Exporter::Define(Material);

            // A material the library holds a file for is that file, whatever the scene states of it.
            const Str  Name = Sanitize(Material.Name, Text::Empty());
            const Str  Path = Str::Print("{0}/{1}.{2}", Profile.Library, Name, kMaterial);
            const Bool Held = !Profile.Library.IsEmpty() && !Name.IsEmpty();

            if (Blob File; Held && Filesystem::Read(Path, File) == Filesystem::Result::Success)
            {
                const Text Content(File.GetData<Char>(), File.GetSize());
                JsonError  Error;

                if (File == nullptr || !JsonDocument::Parse(Content, Definition, Error) || !Definition.IsObject())
                {
                    LOG_W("Model: '{0}' cannot be read as a material, so it folds with none and casts apart", Path);

                    Definition = JsonValue();
                }
                Material.Address = Str::Print("{0}/{1}.{2}", Profile.Mount, Name, kMaterial);
            }

            // One that names a technique of its own is drawn that technique's way, so it folds and gathers with none.
            if (!Definition.IsObject() || !JsonObject(Definition).GetObject("Technique").IsEmpty())
            {
                continue;
            }

            const JsonObject Root(Definition);
            const JsonObject Parameters = Root.GetObject("Parameters");

            Material.Plain = !Profile.Cast.IsEmpty() && !Profile.Cast.Contains([&Parameters](ConstRef<Str> Entry)
            {
                return Parameters.Contains(Entry);
            });

            if (Profile.Fold.IsEmpty())
            {
                continue;
            }

            // What a run holds in common is every image, sampler and parameter but those a draw hands per vertex.
            JsonValue Rest;
            Rest.SetObject();

            Parameters.ForEach([&Profile, &Rest](ConstRef<Str> Key, ConstRef<JsonValue> Value)
            {
                if (!Profile.Fold.Contains(Key))
                {
                    Rest.GetObject().FindOrInsert(Key) = Value;
                }
            });

            // A section left out and one left empty read the same, so neither tells two materials apart.
            const auto Section = [&Root](Text Key)
            {
                const JsonObject Part = Root.GetObject(Key);
                return Part.IsEmpty() ? Str() : JsonDocument::Dump(* Part.GetNode(), Text::Empty());
            };

            Material.Common = Str::Print(
                "{0}|{1}|{2}", Section("Images"), Section("Samplers"), JsonDocument::Dump(Rest, Text::Empty()));
        }
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Sequence<Real32> Baker::Measure(ConstRef<Scene> Decoded)
    {
        Sequence<Real32> Reaches;
        Reaches.Fill(0.0f, Decoded.Joints.GetSize());

        // Every bone a vertex leans on is grown to it, so a vertex blended between bones lies within all of them.
        for (ConstRef<Scene::Vertex> Vertex : Decoded.Vertices)
        {
            for (UInt Influence = 0; Influence < Scene::kInfluences; ++Influence)
            {
                if (Vertex.Weights[Influence] < Scene::kMinWeight)
                {
                    continue;
                }

                const UInt16 Joint = Vertex.Joints[Influence];
                const Real32 Reach = Matrix4x3::Project(Decoded.Joints[Joint].Inverse, Vertex.Position).GetLength();

                Reaches[Joint] = Max(Reaches[Joint], Reach);
            }
        }
        return Reaches;
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Sphere Baker::Enclose(ConstRef<Scene::Clip> Clip, ConstSpan<Scene::Joint> Joints, ConstSpan<Real32> Reaches)
    {
        const UInt Ticks = Clip.Motions.IsEmpty() ? 1 : Clip.Motions[0].Position.GetSize();

        Sequence<Matrix4x3> Locals;
        Sequence<Matrix4x3> Worlds;
        Sequence<Sphere>    Grown;

        Worlds.Fill(Matrix4x3::Identity(), Joints.GetSize());

        for (UInt Tick = 0; Tick < Ticks; ++Tick)
        {
            // A bone the clip leaves still holds its resting pose, and a driven one takes the tick's sample.
            Locals.Clear();

            for (ConstRef<Scene::Joint> Joint : Joints)
            {
                Locals.Append(Matrix4x3::FromTransform(Joint.Position, Joint.Scale, Joint.Rotation));
            }

            for (ConstRef<Scene::Motion> Motion : Clip.Motions)
            {
                if (Tick < Motion.Position.GetSize())
                {
                    Locals[Motion.Joint] = Matrix4x3::FromTransform(
                        Motion.Position[Tick], Motion.Scale[Tick], Motion.Rotation[Tick]);
                }
            }

            // Composed parents first, as the engine's skeleton does, so each bone stands where it is drawn.
            for (UInt Index = 0; Index < Joints.GetSize(); ++Index)
            {
                const SInt16 Parent = Joints[Index].Parent;

                Worlds[Index] = (Parent < 0 ? Locals[Index] : Worlds[Parent] * Locals[Index]);

                if (Reaches[Index] > 0.0f)
                {
                    const Vector3 Scale = Worlds[Index].GetScale();
                    const Real32  Most  = Max(Scale.GetX(), Scale.GetY(), Scale.GetZ());

                    Grown.Append(Sphere(Worlds[Index].GetTranslation(), Reaches[Index] * Most));
                }
            }
        }

        if (Grown.IsEmpty())
        {
            return Sphere(Vector3::Zero(), 0.0f);
        }

        // Centred on the box around every grown bone, and wide enough to hold the farthest of them whole.
        Vector3 Lower = Grown[0].GetCenter();
        Vector3 Upper = Grown[0].GetCenter();

        for (ConstRef<Sphere> Bone : Grown)
        {
            Lower = Vector3::Min(Lower, Bone.GetCenter() - Vector3(Bone.GetRadius()));
            Upper = Vector3::Max(Upper, Bone.GetCenter() + Vector3(Bone.GetRadius()));
        }

        const Vector3 Center = (Lower + Upper) * 0.5f;

        Real32 Radius = 0.0f;

        for (ConstRef<Sphere> Bone : Grown)
        {
            Radius = Max(Radius, Center.GetDistance(Bone.GetCenter()) + Bone.GetRadius());
        }
        return Sphere(Center, Radius);
    }
}
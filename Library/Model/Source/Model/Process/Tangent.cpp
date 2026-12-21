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

#include "Tangent.hpp"
#include <meshoptimizer.h>

// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
// [   CODE   ]
// -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

namespace Studio::Model
{
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    void Tangent::Generate(Ref<Scene> Source)
    {
        if (!Source.Has(Scene::Attribute::Normal) || !Source.Has(Scene::Attribute::TexCoord0))
        {
            return;
        }

        Ref<Sequence<Scene::Vertex>> Vertices = Source.Vertices;
        ConstRef<Sequence<UInt32>>   Indices  = Source.Indices;

        // One frame per corner, weighed the way MikkTSpace does, which is what a normal map is baked against.
        Sequence<Real32> Frames;
        Frames.Resize(Indices.GetSize() * 4);

        meshopt_generateTangents(
            Frames.GetData(),
            Indices.GetData(),
            Indices.GetSize(),
            reinterpret_cast<ConstPtr<Real32>>(AddressOf(Vertices[0].Position)),
            Vertices.GetSize(),
            sizeof(Scene::Vertex),
            reinterpret_cast<ConstPtr<Real32>>(AddressOf(Vertices[0].Normal)),
            sizeof(Scene::Vertex),
            reinterpret_cast<ConstPtr<Real32>>(AddressOf(Vertices[0].TexCoord0)),
            sizeof(Scene::Vertex),
            meshopt_TangentCompatible | meshopt_TangentZeroFallback);

        // Each corner is still its own vertex, so the weld joins the frames that agree and keeps a mirrored seam apart.
        for (UInt Corner = 0; Corner < Indices.GetSize(); ++Corner)
        {
            Ref<Scene::Vertex>     Vertex = Vertices[Indices[Corner]];
            const ConstPtr<Real32> Frame  = Frames.GetData() + Corner * 4;

            // A corner whose texture coordinates pin no direction takes any one off its normal.
            const Vector3 Aside = Steady(Vector3::Perpendicular(Vertex.Normal), Vector3::UnitX());

            // The engine winds its fronts clockwise, which turns the bitangent over from where the sign puts it.
            Vertex.Tangent    = Steady(Vector3(Frame[0], Frame[1], Frame[2]), Aside);
            Vertex.Handedness = -Frame[3];
        }

        Source.Attributes |= Scene::Attribute::Tangent;
    }

    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-
    // -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-

    Vector3 Tangent::Steady(ConstRef<Vector3> Vector, ConstRef<Vector3> Fallback)
    {
        const Real32 Length = Vector.GetLength();
        return IsAlmostZero(Length) ? Fallback : Vector * (1.0f / Length);
    }
}
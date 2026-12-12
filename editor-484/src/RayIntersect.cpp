// =============================================================================
// Ray intersection and BVH traversal
// =============================================================================
// Split out of BVH.cpp for the same reason Shading.cpp was split out of
// RayTracer.cpp: the unit the linker can swap is a whole translation unit, so
// the student's work has to live in a file of its own. See SOLUTION-LIBRARIES.md
// and ASSIGNMENTS.md.
//
// BVH.cpp keeps everything that stays given -- the AABB bookkeeping, build()'s
// setup, and fillTriangleHit(), which populates a Hit once a triangle has been
// intersected. This file holds the six functions that ARE the assignment:
//
//   AABB::intersect       the slab test
//   intersectTriangle     Moller-Trumbore
//   BVH::buildRecursive   median split on the widest centroid axis
//   BVH::intersect        traversal for the nearest hit
//   BVH::occluded         traversal that stops at the first blocker
//   BVH::transmittance    traversal that accumulates through transparent hits
//
// All six move together on purpose. The three traversals are the same loop with
// three different stopping rules, so leaving any one of them in the repo hands
// over the other two.
//
// A note on why fillTriangleHit is NOT part of this: deciding which normal to
// use for shading and which for sidedness is a genuinely subtle piece of
// Whitted-tracer lore that took a bug hunt to get right, and it belongs to the
// shading assignment's territory rather than to "walk a tree and intersect a
// triangle". Students calling it get a correct Hit the moment their traversal
// finds the right triangle, which keeps the failure they are debugging squarely
// inside their own code.

#include "BVH.h"

// transmittance() asks each hit shape for its transparency, so the full
// definition is needed here - BVH.h only forward-declares Shape.
#include "Shape.h"

#include <algorithm>
#include <limits>
#include <cmath>

// ---------------------------------------------------------------- AABB ----

bool AABB::intersect(const Ray &r, const glm::vec3 &invDir, float tMin, float tMax) const
{

    //
    // Watch the degenerate case: a flat box (a floor, any planar mesh) has
    // zero extent on one axis, so tMin == tMax exactly on that slab.
    for (int axis = 0; axis < 3; ++axis)
    {
        // Handle a parallel ray first.
        if (r.direction[axis] == 0.0f)
        {
            // If the ray is parallel to the slab, it only hits if the origin
            // is inside the slab. Otherwise it misses.
            if (r.origin[axis] < mn[axis] || r.origin[axis] > mx[axis])
            {
                return false;
            }
            continue;
        }

        // Compute t0 and t1.
        float t0 = (mn[axis] - r.origin[axis]) * invDir[axis];
        float t1 = (mx[axis] - r.origin[axis]) * invDir[axis];

        // Swap if t0 > t1.
        if (invDir[axis] < 0.0f)
        {
            std::swap(t0, t1);
        }
        // Narrow tMin and tMax.
        tMin = std::max(tMin, t0);
        tMax = std::min(tMax, t1);

        // Return false if tMin > tMax.
        if (tMin > tMax)
        {
            return false;
        }
    }

    return true;
}

bool isEffectivelyZero(const float x)
{
    return (std::abs(x) < 1e-8f);
}

// ------------------------------------------------------------ triangle ----

bool intersectTriangle(const RayTriangle &tri, const Ray &ray,
                       float tMin, float tMax,
                       float &tOut, float &uOut, float &vOut)
{
    const glm::vec3 &point_A = tri.v0;
    const glm::vec3 &point_B = tri.v1;
    const glm::vec3 &point_C = tri.v2;

    const glm::vec3 &edge_AB = point_B - point_A;
    const glm::vec3 &edge_AC = point_C - point_A;

    const glm::vec3 &vector_R0 = ray.origin;
    const glm::vec3 &vector_Rd = ray.direction;

    const glm::vec3 &p = glm::cross(vector_Rd, edge_AC);
    const float det = glm::dot(edge_AB, p);
    // Keep either sign so refraction rays can hit the back of a triangle.
    if (isEffectivelyZero(det))
    {
        return false;
    }

    const float invDet = 1.0f / det;
    const glm::vec3 &fromA = vector_R0 - point_A;
    const float beta = glm::dot(fromA, p) * invDet;
    if (beta < 0.0f || beta > 1.0f)
    {
        return false;
    }

    const glm::vec3 &q = glm::cross(fromA, edge_AB);
    const float gamma = glm::dot(vector_Rd, q) * invDet;
    if (gamma < 0.0f || beta + gamma > 1.0f)
    {
        return false;
    }

    const float t = glm::dot(edge_AC, q) * invDet;
    if (t < tMin || t > tMax)
    {
        return false;
    }

    tOut = t;
    uOut = beta;
    vOut = gamma;
    return true;
}

// ----------------------------------------------------------------- BVH ----

int BVH::buildRecursive(const std::vector<RayTriangle> &tris, int start, int count, int depth)
{
    // TODO(bvh): build one node -- bound it, decide leaf or split, recurse
    // Build the subtree covering indices[start .. start+count) and return the
    // index of the node you created.
    //
    // Push a Node FIRST and remember its index: the recursive calls push
    // their own nodes, so `nodes` reallocates underneath you. Holding a
    // Node& across a recursive call is the classic way to break this.
    //
    // Bound the range, then either stop (a leaf records start and count) or
    // partition it and recurse. std::nth_element on `indices`, keyed on the
    // triangle centroid along the widest axis of the CENTROID bounds, gives
    // a median split in O(n) without sorting.
    //
    // Two stopping rules you need beyond "few enough triangles": a depth cap,
    // and coincident centroids -- an unsplittable set recurses forever
    // because every split puts all the triangles back on one side.
    //
    // Interior nodes must set count = 0; traversal uses count > 0 to mean
    // "leaf".
    //
    // Returning one big leaf (start, count, no recursion) is a legal BVH and
    // renders correctly -- just at brute-force speed. Start there, confirm
    // the image is right, then make it a tree.

    int nodeIndex = static_cast<int>(nodes.size());
    nodes.push_back(Node());

    AABB bounds;
    AABB centroidBounds;
    for (int i = start; i < start + count; ++i)
    {
        const RayTriangle &tri = tris[indices[i]];

        bounds.expand(tri.v0);
        bounds.expand(tri.v1);
        bounds.expand(tri.v2);
        centroidBounds.expand((tri.v0 + tri.v1 + tri.v2) / 3.0f);
    }

    nodes[nodeIndex].box = bounds;

    const int maxLeafSize = 4;
    const int maxDepth = 32;

    int axis = centroidBounds.largestAxis();
    float extent = centroidBounds.mx[axis] - centroidBounds.mn[axis];

    if (count <= maxLeafSize || depth >= maxDepth || extent <= 1e-8f)
    {
        nodes[nodeIndex].start = start;
        nodes[nodeIndex].count = count;
        return nodeIndex;
    }

    int mid = start + count / 2;

    std::nth_element(
        indices.begin() + start,
        indices.begin() + mid,
        indices.begin() + start + count,
        [&tris, axis](int a, int b)
        {
            float ca = (tris[a].v0[axis] + tris[a].v1[axis] + tris[a].v2[axis]) / 3.0f;
            float cb = (tris[b].v0[axis] + tris[b].v1[axis] + tris[b].v2[axis]) / 3.0f;
            return ca < cb;
        });

    int left = buildRecursive(tris, start, mid - start, depth + 1);
    int right = buildRecursive(
        tris, mid, start + count - mid, depth + 1);

    nodes[nodeIndex].left = left;
    nodes[nodeIndex].right = right;
    nodes[nodeIndex].count = 0;

    return nodeIndex;
}

bool BVH::intersect(const std::vector<RayTriangle> &tris,
                    const Ray &ray, float tMin, float tMax, Hit &out) const
{
    // TODO(bvh): traverse for the NEAREST hit
    // Walk the tree from the root and leave `out` describing the CLOSEST
    // triangle hit in [tMin, tMax]; return whether there was one.
    //
    // An explicit stack of node indices rather than recursion: this runs once
    // per pixel per bounce, and the call overhead shows up in the frame time.
    //
    // Test a node's box before opening it, and test it against the nearest
    // hit SO FAR, not against tMax -- that shrinking interval is most of what
    // the tree buys you. count > 0 means a leaf: intersect its triangles.
    // Otherwise push the children.
    //
    // On a hit that beats the current nearest, call fillTriangleHit(); it is
    // given, and handles the normal and texture-coordinate interpolation.
    //
    // Precompute invDir = 1/direction once per ray -- AABB::intersect expects
    // it, and recomputing per node puts three divisions in the hot loop.

    if (nodes.empty())
    {
        return false;
    }

    glm::vec3 invDir = glm::vec3(1.0f) / ray.direction;
    float closest = tMax;
    bool found = false;

    std::vector<int> stack;
    stack.push_back(0);

    while (!stack.empty())
    {
        int nodeIndex = stack.back();
        stack.pop_back();

        const Node &node = nodes[nodeIndex];

        if (!node.box.intersect(ray, invDir, tMin, closest))
        {
            continue;
        }

        if (node.count > 0)
        {
            // Leaf: test each triangle.
            for (int i = 0; i < node.count; ++i)
            {
                int triIndex = indices[node.start + i];
                float t, u, v;

                if (intersectTriangle(tris[triIndex], ray,
                                      tMin, closest, t, u, v))
                {
                    closest = t;
                    fillTriangleHit(tris[triIndex], triIndex,
                                    ray, t, u, v, out);
                    found = true;
                }
            }
        }
        else
        {
            // Interior node: visit both children.
            stack.push_back(node.left);
            stack.push_back(node.right);
        }
    }

    return found;
}

bool BVH::occluded(const std::vector<RayTriangle> &tris,
                   const Ray &ray, float tMin, float tMax,
                   const Shape *ignore) const
{
    // TODO(bvh): traverse for ANY hit -- shadow rays
    // Same walk as intersect(), one stopping rule different: a shadow ray only
    // asks "is anything in the way", so return true at the FIRST hit and stop
    // walking. Nothing shrinks here -- there is no nearest hit to track.
    //
    // `ignore` is the shape the ray started from; skip its triangles. Without
    // that, a surface shadows itself and everything goes black.
    if (nodes.empty())
    {
        return false;
    }

    glm::vec3 invDir = glm::vec3(1.0f) / ray.direction;

    std::vector<int> stack;
    stack.push_back(0);

    while (!stack.empty())
    {
        int nodeIndex = stack.back();
        stack.pop_back();

        const Node &node = nodes[nodeIndex];

        if (!node.box.intersect(ray, invDir, tMin, tMax))
        {
            continue;
        }

        if (node.count > 0)
        {
            for (int i = 0; i < node.count; ++i)
            {
                int triIndex = indices[node.start + i];
                const RayTriangle &tri = tris[triIndex];

                if (ignore && tri.shape == ignore)
                {
                    continue;
                }

                float t, u, v;
                if (intersectTriangle(tri, ray, tMin, tMax, t, u, v))
                {
                    return true;
                }
            }
        }
        else
        {
            stack.push_back(node.left);
            stack.push_back(node.right);
        }
    }

    return false;
}

float BVH::transmittance(const std::vector<RayTriangle> &tris,
                         const Ray &ray, float tMin, float tMax,
                         const Shape *ignore) const
{
    // TODO(bvh): traverse accumulating through transparent surfaces
    // The third stopping rule. occluded() cannot answer this question: it
    // stops at the first triangle, which makes a sheet of glass shadow exactly
    // like a brick.
    //
    // Walk the whole ray, and for every triangle actually hit multiply a
    // running factor by that shape's getTransparency(). Return 1 for a clear
    // line of sight, 0 once anything opaque is in the way.
    //
    // Each surface crossed takes its cut, so a solid block contributes twice
    // -- once entering, once leaving. That is wanted, not a bug: a thick
    // object should shadow more than a pane of glass.
    //
    // Two early exits keep this affordable: an opaque hit ends it outright,
    // and so does a factor small enough to be indistinguishable from black.
    //
    // Returning 1.0f is the no-shadow checkpoint; returning
    // occluded(...) ? 0.0f : 1.0f gives you hard shadows to build on.
    if (nodes.empty())
    {
        return 1.0f;
    }

    glm::vec3 invDir = glm::vec3(1.0f) / ray.direction;
    float transmission = 1.0f;

    std::vector<int> stack;
    stack.push_back(0);

    while (!stack.empty())
    {
        int nodeIndex = stack.back();
        stack.pop_back();

        const Node &node = nodes[nodeIndex];

        if (!node.box.intersect(ray, invDir, tMin, tMax))
        {
            continue;
        }

        if (node.count > 0)
        {
            for (int i = 0; i < node.count; ++i)
            {
                int triIndex = indices[node.start + i];
                const RayTriangle &tri = tris[triIndex];

                if (ignore && tri.shape == ignore)
                {
                    continue;
                }

                float t, u, v;
                if (intersectTriangle(tri, ray, tMin, tMax, t, u, v))
                {
                    // Treat triangles without a material owner as opaque.
                    float transparency =
                        tri.shape ? tri.shape->getTransparency() : 0.0f;

                    transmission *= transparency;

                    if (transmission <= 1e-4f)
                    {
                        return 0.0f;
                    }
                }
            }
        }
        else
        {
            stack.push_back(node.left);
            stack.push_back(node.right);
        }
    }

    return transmission;
}

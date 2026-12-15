// Minimal Alembic curve dumper — verified pattern on Windows + vcpkg Alembic.
// Prints per-curve nVerts, knot count and full knot sequence, plus point bbox.
//
// Build: see references/windows-build-recipe.md (vcvarsall x64 first, vcpkg paths in
// VCPKG_INC / VCPKG_LIB, never overwrite LIB).
#include <Alembic/AbcCoreOgawa/All.h>
#include <Alembic/AbcCoreFactory/All.h>
#include <Alembic/AbcGeom/All.h>

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>

using namespace Alembic::AbcGeom;
using namespace Alembic::Abc;

// getFullName() already starts with '/': compare directly against paths like
// "/root_curve/render_curve/curve". Do NOT prepend another '/'.
static bool is_curve(const IObject& in_obj)
{
  return ICurves::matches(in_obj.getHeader());
}

static void dump_curves(const IObject& in_obj, size_t max_curves)
{
  ICurves l_curves(in_obj, kWrapExisting);
  auto l_schema = l_curves.getSchema();

  // Sample proxies must be held; pull the arrays into owners before .size().
  auto l_pos_sample  = l_schema.getValue();          // IPolyMesh/ICurves sample
  auto l_sample_sel  = ISampleSelector((index_t)0);
  auto l_nv_sample   = l_schema.getCurvesNumVertices(l_sample_sel); // Int32ArraySamplePtr
  auto l_pos_sample2 = l_schema.getPositions(l_sample_sel);          // P3fArraySamplePtr
  auto l_knot_sample = l_schema.getKnots(l_sample_sel);              // FloatArraySamplePtr

  std::vector<int32_t> l_nv;
  if (l_nv_sample) {
    l_nv.assign(l_nv_sample->get(), l_nv_sample->get() + l_nv_sample->size());
  }
  std::vector<V3f> l_pos;
  if (l_pos_sample2) {
    l_pos.assign(l_pos_sample2->get(), l_pos_sample2->get() + l_pos_sample2->size());
  }
  std::vector<float> l_knots;
  if (l_knot_sample) {
    l_knots.assign(l_knot_sample->get(), l_knot_sample->get() + l_knot_sample->size());
  }

  std::printf("== %s  base=%d wrap=%d type=%d\n",
              std::string(in_obj.getFullName()).c_str(),
              (int)l_schema.getBasis(),
              (int)l_schema.getWrap(),
              (int)l_schema.getType());
  std::printf("   numCurves=%zu  numPoints=%zu  numKnots=%zu\n",
              l_nv.size(), l_pos.size(), l_knots.size());

  // Global point bbox
  if (!l_pos.empty()) {
    V3f l_lo = l_pos[0], l_hi = l_pos[0];
    for (const auto& p : l_pos) {
      for (int a = 0; a < 3; ++a) {
        l_lo[a] = std::min(l_lo[a], p[a]);
        l_hi[a] = std::max(l_hi[a], p[a]);
      }
    }
    std::printf("   bbox lo=(%f %f %f) hi=(%f %f %f)\n",
                l_lo[0], l_lo[1], l_lo[2], l_hi[0], l_hi[1], l_hi[2]);
  }

  size_t l_off = 0;
  for (size_t c = 0; c < l_nv.size() && c < max_curves; ++c) {
    const int l_sz = l_nv[c];
    std::printf("   curve[%zu] nv=%d", c, l_sz);
    if (l_off + (size_t)l_sz <= l_pos.size()) {
      std::printf("  pts:");
      for (int k = 0; k < l_sz && k < 4; ++k) {
        const auto& p = l_pos[l_off + (size_t)k];
        std::printf(" (%g %g %g)", p[0], p[1], p[2]);
      }
    }
    std::printf("\n");
    l_off += (size_t)l_sz;
  }

  // Full knot sequence for the first few curves: report count vs nv as well,
  // since numKnots == nv + 4 is the spec that must hold per curve.
  std::printf("   knot count=%zu\n   knots:", l_knots.size());
  for (size_t i = 0; i < l_knots.size(); ++i) {
    std::printf(" %g", l_knots[i]);
  }
  std::printf("\n");
}

static bool find_curves(const IObject& in_obj, const std::string& path, IObject& out)
{
  if (is_curve(in_obj) && std::string(in_obj.getFullName()) == path) {
    out = in_obj;
    return true;
  }
  for (size_t i = 0; i < in_obj.getNumChildren(); ++i) {
    if (find_curves(in_obj.getChild(i), path, out)) return true;
  }
  return false;
}

int main(int argc, char** argv)
{
  if (argc < 2) { std::printf("usage: abcread file.abc [objectPath [maxCurves]]\n"); return 2; }

  Alembic::AbcCoreFactory::IFactory l_factory;
  auto l_arch = l_factory.getArchive(argv[1]);
  std::printf("readable=%d\n", (int)(bool)l_arch);
  if (!l_arch) return 1;

  if (argc >= 3) {
    IObject l_hit;
    if ((bool)find_curves(l_arch.getTop(), argv[2], l_hit)) {
      dump_curves(l_hit, argc >= 4 ? (size_t)std::atoi(argv[3]) : 4);
    }
    else {
      std::printf("no curve object at %s\n", argv[2]);
    }
    return 0;
  }

  // Without a path, dump every curve object found (first N curves each).
  std::vector<IObject> l_stack{l_arch.getTop()};
  while (!l_stack.empty()) {
    IObject l_obj = l_stack.back();
    l_stack.pop_back();
    if (is_curve(l_obj)) { dump_curves(l_obj, 8); continue; }
    for (size_t i = 0; i < l_obj.getNumChildren(); ++i) l_stack.push_back(l_obj.getChild(i));
  }
  return 0;
}

//
// Created by TD on 2025/9/3.
//

#include "export_xgen_abc.h"

#include <boost/scope/scope_exit.hpp>

#include <maya_plug/data/maya_display.h>
#include <maya_plug/data/maya_file_io.h>
#include <maya_plug/data/reference_file.h>
#include <maya_plug/data/xgen_curve.h>
#include <maya_plug/fmt/fmt_dag_path.h>
#include <maya_plug/fmt/fmt_warp.h>

#include <Alembic/Abc/ArchiveInfo.h>
#include <Alembic/Abc/Foundation.h>
#include <Alembic/Abc/TypedArraySample.h>
#include <Alembic/AbcCoreAbstract/TimeSampling.h>
#include <Alembic/AbcCoreOgawa/All.h>
#include <Alembic/AbcGeom/All.h>
#include <Alembic/AbcGeom/FaceSetExclusivity.h>
#include <Alembic/AbcGeom/Foundation.h>
#include <Alembic/AbcGeom/GeometryScope.h>
#include <Alembic/AbcGeom/OFaceSet.h>
#include <Alembic/AbcGeom/OGeomParam.h>
#include <Alembic/AbcGeom/OPolyMesh.h>
#include <Alembic/AbcGeom/OXform.h>
#include <Alembic/AbcGeom/XformOp.h>
#include <array>
#include <filesystem>
#include <limits>
#include <maya/MAnimControl.h>
#include <maya/MArgDatabase.h>
#include <maya/MDagPath.h>
#include <maya/MDistance.h>
#include <maya/MDoubleArray.h>
#include <maya/MFn.h>
#include <maya/MFnDagNode.h>
#include <maya/MFnMesh.h>
#include <maya/MFnNurbsCurve.h>
#include <maya/MItSelectionList.h>
#include <maya/MPointArray.h>
#include <maya/MSelectionList.h>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <xgen/src/sggeom/SgVec3T.h>
#include <xgen/src/sggeom/SgXform3T.h>
#include <xgen/src/xgcore/XgCreator.h>
#include <xgen/src/xgcore/XgDescription.h>
#include <xgen/src/xgcore/XgGenerator.h>
#include <xgen/src/xgcore/XgPalette.h>
#include <xgen/src/xgcore/XgPatch.h>
#include <xgen/src/xgcore/XgPrimitive.h>
#include <xgen/src/xgcore/XgRenderer.h>
#include <xgen/src/xgcore/XgUtil.h>
#include <xgen/src/xgprimitive/XgArchivePrimitive.h>
#include <xgen/src/xgprimitive/XgCardPrimitive.h>
#include <xgen/src/xgprimitive/XgSpherePrimitive.h>
#include <xgen/src/xgprimitive/XgSplinePrimitive.h>
#include <xgen/src/xgrenderer/XgRenderAPI.h>
#include <xgen/src/xgrenderer/XgRenderAPIUtils.h>

namespace doodle::maya_plug {

class xgen_alembic_out {
 public:
  using time_sampling_ptr      = Alembic::AbcCoreAbstract::TimeSamplingPtr;
  using o_archive_ptr          = std::shared_ptr<Alembic::Abc::OArchive>;
  using o_box3d_property_ptr   = std::shared_ptr<Alembic::Abc::OBox3dProperty>;
  using o_xform_ptr            = std::shared_ptr<Alembic::AbcGeom::OXform>;
  using o_curve_ptr            = std::shared_ptr<Alembic::AbcGeom::OCurves>;
  using o_curve_sample_ptr     = std::shared_ptr<Alembic::AbcGeom::OCurvesSchema::Sample>;
  using o_string_property_ptr  = std::shared_ptr<Alembic::Abc::OStringArrayProperty>;
  using o_bool_property_ptr    = std::shared_ptr<Alembic::Abc::OBoolProperty>;
  using o_int16_property_ptr   = std::shared_ptr<Alembic::Abc::OInt16Property>;
  using o_int32_geom_param_ptr = std::shared_ptr<Alembic::AbcGeom::OInt32GeomParam>;

 private:
  MTime begin_time_{};
  FSys::path out_path_{};
  xgen_curve_refit_option refit_opt_{};

  o_archive_ptr o_archive_{};
  time_sampling_ptr shape_time_sampling_{};
  time_sampling_ptr transform_time_sampling_{};

  std::int32_t shape_time_index_{};
  std::int32_t transform_time_index_{};
  o_box3d_property_ptr o_box3d_property_ptr_{};
  o_int16_property_ptr o_guide_tag_prop_{};
  o_int32_geom_param_ptr o_guide_tag_geom_param_{};

  o_xform_ptr o_xform_root_ptr_{};
  o_xform_ptr o_xform_curve_ptr_{};
  o_xform_ptr o_xform_guide_ptr_{};
  o_curve_ptr o_render_curve_ptr_{};
  o_curve_ptr o_guide_curve_ptr_{};

  struct curve_data {
    std::vector<std::int32_t> vertices_{};
    std::vector<Alembic::Abc::V3f> points_{};
    std::vector<Alembic::Abc::V2f> uvs_{};
    std::vector<std::float_t> widths_{};
    std::vector<std::float_t> knots_{};
    operator bool() const { return !vertices_.empty() && !points_.empty() && !widths_.empty() && !knots_.empty(); }
  };

  curve_data render_curve_data_{};
  curve_data guide_curve_data_{};

  void append_guide_curve(const XgGuide& in_guide) {
    const auto& l_orig_points  = in_guide.iOrigGuideGeom();
    const auto& l_user_points  = in_guide.iGuideGeom();
    const auto& l_cache_points = in_guide.cGuideGeom();
    const auto* l_points =
        !l_orig_points.empty() ? &l_orig_points : (!l_user_points.empty() ? &l_user_points : &l_cache_points);
    const auto l_size = l_points->size();
    if (l_size < 2) return;

    std::vector<xgen_curve::point_t> l_cvs(l_size);
    std::vector<double> l_widths(l_size);
    for (auto j = 0; j < l_size; ++j) {
      const auto& l_pt = (*l_points)[j];
      l_cvs[j]         = {l_pt[0], l_pt[1], l_pt[2]};
      l_widths[j] = std::clamp(in_guide.radius(j), 0.0, static_cast<double>(std::numeric_limits<std::float_t>::max()));
    }

    if (auto l_curve = xgen_curve::create(l_cvs, refit_opt_); l_curve) {
      l_cvs    = l_curve->resample();
      l_widths = l_curve->resample_widths(l_widths);
    }

    const auto l_out_size = l_cvs.size();
    if (l_out_size < 2) return;

    const auto l_root_u = boost::numeric_cast<float>(in_guide.u());
    const auto l_root_v = boost::numeric_cast<float>(in_guide.v());

    guide_curve_data_.vertices_.emplace_back(boost::numeric_cast<std::int32_t>(l_out_size));
    for (auto j = 0; std::cmp_less(j, l_out_size); ++j) {
      const auto& l_pt = l_cvs[j];
      guide_curve_data_.points_.emplace_back(
          boost::numeric_cast<float>(l_pt[0]), boost::numeric_cast<float>(l_pt[1]), boost::numeric_cast<float>(l_pt[2])
      );
      guide_curve_data_.widths_.emplace_back(boost::numeric_cast<std::float_t>(l_widths[j]));
      guide_curve_data_.uvs_.emplace_back(l_root_u, l_root_v);
    }
    const auto l_span = l_out_size > g_degree ? l_out_size - g_degree : 0;
    guide_curve_data_.knots_.insert(guide_curve_data_.knots_.end(), g_degree + 1, 0.f);
    for (std::size_t j = 1; j < l_span; ++j) {
      guide_curve_data_.knots_.emplace_back(boost::numeric_cast<std::float_t>(j));
    }
    guide_curve_data_.knots_.insert(
        guide_curve_data_.knots_.end(), g_degree + 1, l_span > 0 ? boost::numeric_cast<std::float_t>(l_span) : 0.f
    );
  }

  void write_curve_sample(curve_data& in_data, const o_curve_ptr& in_curve_ptr) {
    Alembic::AbcGeom::OCurvesSchema::Sample l_curve_sample{};
    l_curve_sample.setBasis(Alembic::AbcGeom::kBsplineBasis);
    l_curve_sample.setWrap(Alembic::AbcGeom::kNonPeriodic);
    l_curve_sample.setType(Alembic::AbcGeom::kCubic);
    l_curve_sample.setCurvesNumVertices(in_data.vertices_);
    l_curve_sample.setPositions(in_data.points_);
    l_curve_sample.setWidths(
        Alembic::AbcGeom::OFloatGeomParam::Sample{in_data.widths_, Alembic::AbcGeom::kVertexScope}
    );
    if (!in_data.uvs_.empty()) {
      l_curve_sample.setUVs(Alembic::AbcGeom::OV2fGeomParam::Sample{in_data.uvs_, Alembic::AbcGeom::kVertexScope});
    }
    l_curve_sample.setKnots(in_data.knots_);
    auto& l_curve = in_curve_ptr->getSchema();
    l_curve.set(l_curve_sample);
  }

  void open() {
    if (auto l_p = out_path_.parent_path(); !FSys::exists(l_p)) FSys::create_directories(l_p);
    display_info(
        "检查到帧率 {}({}), 当前帧 {}({})", maya_plug::details::fps(), maya_plug::details::spf(), begin_time_.value(),
        begin_time_.as(MTime::kSeconds)
    );
    shape_time_sampling_ = std::make_shared<Alembic::AbcCoreAbstract::TimeSampling>(
        maya_plug::details::spf(), begin_time_.as(MTime::kSeconds)
    );
    transform_time_sampling_ = std::make_shared<Alembic::AbcCoreAbstract::TimeSampling>(
        maya_plug::details::spf(), begin_time_.as(MTime::kSeconds)
    );
    o_archive_ = std::make_shared<Alembic::Abc::OArchive>(std::move(
        Alembic::Abc::v12::CreateArchiveWithInfo(
            Alembic::AbcCoreOgawa::WriteArchive{}, out_path_.generic_string(), "doodle alembic"s,
            maya_plug::maya_file_io::get_current_path().generic_string(), Alembic::Abc::ErrorHandler::kThrowPolicy
        )
    ));

    if (!o_archive_->valid()) {
      throw_exception(doodle_error{fmt::format("not open file {}", out_path_)});
    }

    shape_time_index_     = o_archive_->addTimeSampling(*shape_time_sampling_);
    transform_time_index_ = o_archive_->addTimeSampling(*transform_time_sampling_);

    o_box3d_property_ptr_ = std::make_shared<o_box3d_property_ptr::element_type>(
        std::move(Alembic::AbcGeom::CreateOArchiveBounds(*o_archive_, transform_time_index_))
    );

    if (!o_box3d_property_ptr_->valid()) {
      throw_exception(doodle_error{fmt::format("not open file {}", out_path_)});
    }
    {  // 创建根组
      o_xform_root_ptr_ =
          std::make_shared<Alembic::AbcGeom::OXform>(o_archive_->getTop(), "root_curve", transform_time_index_);
      auto& l_xform = o_xform_root_ptr_->getSchema();
      Alembic::AbcGeom::XformSample l_sample{};
      l_xform.set(l_sample);
    }
    {  // 创建渲染曲线组
      o_xform_curve_ptr_ = std::make_shared<Alembic::AbcGeom::OXform>(
          *o_xform_root_ptr_, "render_curve", Alembic::Abc::kFull, transform_time_index_
      );
      auto& l_xform = o_xform_curve_ptr_->getSchema();
      Alembic::AbcGeom::XformSample l_sample{};
      l_xform.set(l_sample);
    }
    {  // 创建引导曲线组
      o_xform_guide_ptr_ = std::make_shared<Alembic::AbcGeom::OXform>(
          *o_xform_root_ptr_, "guide_curve", Alembic::Abc::kFull, transform_time_index_
      );
      auto& l_xform = o_xform_guide_ptr_->getSchema();
      Alembic::AbcGeom::XformSample l_sample{};
      l_xform.set(l_sample);
    }
    {
      // 设置 o_xform_guide_ptr_ 的用户属性 "groom_guide" 为 1，表示这是一个引导曲线组
      auto l_guide_user_props = o_xform_guide_ptr_->getSchema().getUserProperties();
      Alembic::Abc::MetaData l_meta_data{};
      Alembic::AbcGeom::SetGeometryScope(l_meta_data, Alembic::AbcGeom::kConstantScope);
      o_guide_tag_prop_ =
          std::make_shared<Alembic::Abc::OInt16Property>(l_guide_user_props, "groom_guide", l_meta_data);
      o_guide_tag_prop_->set(static_cast<std::int16_t>(1));
    }

    o_render_curve_ptr_ = std::make_shared<Alembic::AbcGeom::OCurves>(
        *o_xform_curve_ptr_, "curve", Alembic::Abc::kFull, shape_time_index_, shape_time_sampling_
    );
    o_guide_curve_ptr_ = std::make_shared<Alembic::AbcGeom::OCurves>(
        *o_xform_guide_ptr_, "curve_guide", Alembic::Abc::kFull, shape_time_index_, shape_time_sampling_
    );

    {
      // UE Groom 导入优先读取 Curves 的几何参数(arbGeomParams)而非 Xform 用户属性。
      auto l_guide_arb_geom_params = o_guide_curve_ptr_->getSchema().getArbGeomParams();
      o_guide_tag_geom_param_      = std::make_shared<Alembic::AbcGeom::OInt32GeomParam>(
          l_guide_arb_geom_params, "groom_guide", false, Alembic::AbcGeom::kConstantScope, 1
      );

      constexpr std::array<std::int32_t, 1> l_guide_flag{1};
      o_guide_tag_geom_param_->set(
          Alembic::AbcGeom::OInt32GeomParam::Sample(
              Alembic::Abc::Int32ArraySample{l_guide_flag.data(), l_guide_flag.size()}, Alembic::AbcGeom::kConstantScope
          )
      );
    }
  }
  static constexpr auto g_degree{3};
  void creare_curve(
      const std::vector<xgen_curve::point_t>& in_point, std::vector<Alembic::Abc::V3f>& out_points,
      std::vector<std::float_t>& out_knots
  ) {
    const auto l_size = in_point.size();
    out_points.reserve(l_size + out_points.size());
    out_knots.reserve(l_size + g_degree + 1 + out_knots.size());
    for (auto j = 0; std::cmp_less(j, l_size); j++) {
      out_points.emplace_back(
          boost::numeric_cast<float>(in_point[j][0]), boost::numeric_cast<float>(in_point[j][1]),
          boost::numeric_cast<float>(in_point[j][2])
      );
    }
    const auto l_span = l_size > g_degree ? l_size - g_degree : 0;
    out_knots.insert(out_knots.end(), g_degree + 1, 0.f);
    for (std::size_t j = 1; j < l_span; ++j) {
      out_knots.emplace_back(boost::numeric_cast<std::float_t>(j));
    }
    out_knots.insert(out_knots.end(), g_degree + 1, l_span > 0 ? boost::numeric_cast<std::float_t>(l_span) : 0.f);
  }

 public:
  explicit xgen_alembic_out(FSys::path in_path, const MTime& in_begin_time, xgen_curve_refit_option in_refit_opt)
      : begin_time_(in_begin_time), out_path_(std::move(in_path)), refit_opt_(in_refit_opt) {
    open();
  };

  void write_guides_from_primitive(XgPrimitive* in_primitive) {
    if (!in_primitive) return;
    const auto l_num_guides = in_primitive->numGuides();
    if (l_num_guides <= 0) return;

    for (auto i = 0; i < l_num_guides; ++i) {
      auto* l_guide = in_primitive->guide(boost::numeric_cast<unsigned int>(i));
      if (!l_guide) continue;
      append_guide_curve(*l_guide);
    }
  }

  void write_begin() {
    render_curve_data_ = {};
    guide_curve_data_  = {};
  }

  void write_section(XGenRenderAPI::PrimitiveCache* in_cache, XgPatch* in_patch) {
    using namespace XGenRenderAPI;
    if (!in_cache->get(PrimitiveCache::PrimIsSpline)) return;
    auto& l_curve_data = render_curve_data_;

    auto l_num_samples = in_cache->get(PrimitiveCache::NumMotionSamples);
    // 只采样一次, 不使用运动模糊, 保留迭代, 后期可加入运动模糊
    for (auto i = 0; i < l_num_samples; i++) {
      auto* l_pos               = in_cache->get(PrimitiveCache::Points, i);
      // auto* l_width         = in_cache->get(PrimitiveCache::Widths);
      // auto l_width_size     = in_cache->getSize(PrimitiveCache::Widths);

      auto l_num                = in_cache->get(PrimitiveCache::NumVertices, i);
      const auto l_num_size     = in_cache->getSize2(PrimitiveCache::NumVertices, i);
      const auto l_total_points = in_cache->getSize2(PrimitiveCache::Points, i);
      l_curve_data.points_.reserve(l_total_points + l_curve_data.points_.size());
      l_curve_data.knots_.reserve(l_total_points + l_num_size * 2 + l_curve_data.knots_.size());
      l_curve_data.vertices_.reserve(l_num_size + l_curve_data.vertices_.size());
      l_curve_data.uvs_.reserve(l_total_points + l_curve_data.uvs_.size());
      // 获取宽度 width
      l_curve_data.widths_.reserve(l_total_points + l_curve_data.widths_.size());
      // 宽度: PrimitiveCache::Widths 是逐顶点的最终宽度, width 表达式、widthRamp 宽度渐变、
      // taper 都已经由 XGen 烘焙在里面, 数量为 sum(max(NumVertices[z] - 2, 0)), 即每条曲线
      // 与下面写入的顶点窗口([起点 + 1, 起点 + 1 + (顶点数 - 2)))一一对应。
      // 参考 devkit 中的渲染器实现: xgenArnoldProcedural/XgArnoldProcedural.cpp 直接
      //   radius[w] = pWidths[w] * 0.5f  (XGen 的宽度是直径, Arnold 需要半径)
      // xgenRendermanProcedural/XgRendermanProcedural.cpp 同样直接使用 varying float width,
      // 二者都不再自行乘一次 ramp/taper。
      // 因此这里必须按顶点原样取用: 若再乘一次 ramp/taper, 宽度会被重复衰减,
      // 导出结果比 Maya 自带导出更细(存在 widthRamp 时尤其明显)。
      unsigned int l_expected_widths{};
      for (auto z = 0; z < l_num_size; ++z) {
        if (l_num[z] > 2) l_expected_widths += static_cast<unsigned int>(l_num[z]) - 2;
      }
      const auto l_widths_size = in_cache->getSize(PrimitiveCache::Widths);
      // 逐顶点宽度数量与顶点数不匹配(理论上不会发生)时退回常量宽度
      const auto* l_vertex_width =
          l_widths_size > 0 && l_widths_size == l_expected_widths ? in_cache->get(PrimitiveCache::Widths) : nullptr;
      const auto l_const_width = in_cache->get(PrimitiveCache::ConstantWidth);

      // U_XS/V_XS 是 XGen 提供的表面根部 UV（每图元一个值，逐顶点展开）
      const bool l_has_uv      = in_cache->getSize(PrimitiveCache::U_XS) == l_num_size &&
                                 in_cache->getSize(PrimitiveCache::V_XS) == l_num_size;
      const auto* l_u          = l_has_uv ? in_cache->get(PrimitiveCache::U_XS) : nullptr;
      const auto* l_v          = l_has_uv ? in_cache->get(PrimitiveCache::V_XS) : nullptr;
      const auto* l_face_id    = l_has_uv ? in_cache->get(PrimitiveCache::FaceID_XS) : nullptr;

      std::size_t l_index_off{};
      // 逐顶点宽度按曲线顺序紧密排列, 每条曲线 (顶点数 - 2) 个, 因此单独维护一个宽度下标
      std::size_t l_width_off{};
      for (auto z = 0; z < l_num_size; ++z) {
        const auto l_curve_verts = l_num[z];
        boost::scope::scope_exit l_exit{[&]() {
          l_index_off += l_curve_verts;
          if (l_curve_verts > 2) l_width_off += static_cast<std::size_t>(l_curve_verts) - 2;
        }};
        // 顶点数 <= 2 的曲线无法构成有意义的 cubic 曲线（去掉首尾后 <= 0），
        // 且负值传入 Alembic 内部会触发 boost::numeric_cast::negative_overflow
        if (l_curve_verts <= 2) continue;

        const auto l_store_verts = l_curve_verts - 2;

        std::vector<xgen_curve::point_t> l_cvs(l_store_verts);
        std::vector<double> l_widths(l_store_verts);
        for (std::size_t j = 0; j < l_store_verts; ++j) {
          const auto& l_pt = l_pos[l_index_off + 1 + j];
          l_cvs[j]         = {l_pt.x, l_pt.y, l_pt.z};
          l_widths[j]      = l_vertex_width ? l_vertex_width[l_width_off + j] : l_const_width;
        }

        if (auto l_curve = xgen_curve::create(l_cvs, refit_opt_); l_curve) {
          l_cvs    = l_curve->resample();
          l_widths = l_curve->resample_widths(l_widths);
        }

        const auto l_point_count = l_cvs.size();
        creare_curve(l_cvs, l_curve_data.points_, l_curve_data.knots_);
        l_curve_data.vertices_.emplace_back(boost::numeric_cast<std::int32_t>(l_point_count));

        // 宽度展开到每个顶点（kVertexScope）: 顶点数与上面写入的 Points 完全一致
        for (auto&& l_w : l_widths) l_curve_data.widths_.emplace_back(boost::numeric_cast<std::float_t>(l_w));

        // 将根 UV 展开到每个顶点（kVertexScope）
        if (l_has_uv) {
          std::double_t l_u_val{}, l_v_val{};
          in_patch->evalUV(l_face_id[z], l_u[z], l_v[z], l_u_val, l_v_val);
          l_curve_data.uvs_.insert(
              l_curve_data.uvs_.end(), l_point_count,
              Alembic::Abc::V2f{boost::numeric_cast<std::float_t>(l_u_val), boost::numeric_cast<std::float_t>(l_v_val)}
          );
        }
      }

      break;
    }
  };

  void write_end() {
    DOODLE_CHICK(
        render_curve_data_.widths_.size() == render_curve_data_.points_.size(),
        "xgen 渲染曲线的宽度数量 {} 与顶点数量 {} 不一致", render_curve_data_.widths_.size(),
        render_curve_data_.points_.size()
    );
    DOODLE_CHICK(
        guide_curve_data_.widths_.size() == guide_curve_data_.points_.size(),
        "xgen 引导曲线的宽度数量 {} 与顶点数量 {} 不一致", guide_curve_data_.widths_.size(),
        guide_curve_data_.points_.size()
    );

    if (render_curve_data_) write_curve_sample(render_curve_data_, o_render_curve_ptr_);
    if (guide_curve_data_) write_curve_sample(guide_curve_data_, o_guide_curve_ptr_);

    Alembic::Abc::Box3d l_box{};
    for (auto&& i : render_curve_data_.points_) l_box.extendBy(i);
    for (auto&& i : guide_curve_data_.points_) l_box.extendBy(i);
    o_box3d_property_ptr_->set(l_box);
  }
};

class XgenRender : public XGenRenderAPI::ProceduralCallbacks {
  std::string ir_render_cam_;
  std::string ir_render_cam_fov_;
  std::string ir_render_cam_xform_;
  std::string ir_render_cam_ratio_;
  std::shared_ptr<xgen_alembic_out> o_alembic_out_;
  XgPatch* xgen_patch_{};
  bool measure_length_{false};
  double* max_len_{nullptr};

  void init_render_cam_() {
    const static auto l_b_camera_ortho{false};
    const static auto l_camera_pos{SgVec3d{-48.4233, 29.8617, -21.2033}};
    const static auto l_camera_fov{54.432224};
    const static std::array<float, 16> l_camera_xform{-0.397148, 0.446873,  0.80161,  0,        5.55112e-17, 0.873446,
                                                      -0.48692,  0,         0.917755, 0.193379, 0.346887,    0,
                                                      0.228188,  -0.343197, 60.712,   1};
    const static auto l_camera_ratio{1.0};
    ir_render_cam_ = fmt::format("{},{},{},{}", l_b_camera_ortho, l_camera_pos[0], l_camera_pos[1], l_camera_pos[2]);
    ir_render_cam_fov_   = fmt::format("{}", l_camera_fov);
    ir_render_cam_xform_ = fmt::format("{}", fmt::join(l_camera_xform, ","));
    ir_render_cam_ratio_ = fmt::format("{}", l_camera_ratio);
  }

 public:
  xgen_abc_export* p_owner;
  XgenRender(xgen_abc_export* in_owner, const std::shared_ptr<xgen_alembic_out>& in_out, XgPatch* in_patch)
      : p_owner{in_owner}, o_alembic_out_(in_out), xgen_patch_{in_patch} {
    init_render_cam_();
  }

  XgenRender(xgen_abc_export* in_owner, XgPatch* in_patch, double* in_max_len)
      : p_owner{in_owner}, xgen_patch_{in_patch}, measure_length_{true}, max_len_{in_max_len} {
    init_render_cam_();
  }

  ~XgenRender() override;
  void flush(const char* in_geom, XGenRenderAPI::PrimitiveCache* in_cache) override;
  void measure_section(XGenRenderAPI::PrimitiveCache* in_cache);
  void log(const char* in_str) override;
  bool get(EBoolAttribute) const override;
  float get(EFloatAttribute) const override;
  const char* get(EStringAttribute) const override;
  const float* get(EFloatArrayAttribute) const override;
  unsigned getSize(EFloatArrayAttribute) const override;
  const char* getOverride(const char* in_name) const override;
  /// getTransform返回给定归一化快门时间下世界空间中的当前对象变换
  void getTransform(float in_time, XGenRenderAPI::mat44& out_mat) const override;
  /**
   * getArchiveFoundingBox原始的XGen Renderman程序正在解析肋骨文件的第一行，以获取BBOX注释。
   * fscanf（fd，“##BBOX%lf%lf%lf%lf%lf”，&xmin，&xmax，&ymin，&ymax，&zmin，&zmax）；
   * 渲染器可能有更好的方法从文件名查询存档边界框。返回out_box中存档文件的边界框。（最小x，最大x，最小y，最大y，最小z，最大z）。
   * 如果成功，则返回true，否则返回false。对Proceduralcallback：：getArchiveBundingBox（）的调用在内部缓存，
   * 因此每个文件名只应调用一次该方法。可以通过调用PrimitiveCache:：getArchiveBoundingBox（）来使用缓存，
   * 该方法返回缓存的边界框，或者如果尚未调用，则使用此方法进行查询。如果返回false，则将使用默认的边界框（-0.5,0.5,0.0,1.0,-0.5,0.5）。
   *
   */
  bool getArchiveBoundingBox(const char* in_filename, XGenRenderAPI::bbox& out_bbox) const override;
};
XgenRender::~XgenRender() = default;
void XgenRender::flush(const char* in_geom, XGenRenderAPI::PrimitiveCache* in_cache) {
  if (measure_length_) {
    measure_section(in_cache);
    return;
  }
  o_alembic_out_->write_section(in_cache, xgen_patch_);
}
void XgenRender::measure_section(XGenRenderAPI::PrimitiveCache* in_cache) {
  using namespace XGenRenderAPI;
  if (!in_cache->get(PrimitiveCache::PrimIsSpline)) return;
  if (!max_len_) return;

  auto* l_pos           = in_cache->get(PrimitiveCache::Points, 0);
  auto l_num            = in_cache->get(PrimitiveCache::NumVertices, 0);
  const auto l_num_size = in_cache->getSize2(PrimitiveCache::NumVertices, 0);

  std::size_t l_index_off{};
  for (auto z = 0; z < l_num_size; ++z) {
    const auto l_curve_verts = l_num[z];
    boost::scope::scope_exit l_exit{[&]() { l_index_off += l_curve_verts; }};
    if (l_curve_verts <= 2) continue;

    const auto l_store_verts = l_curve_verts - 2;
    double l_total{};
    for (std::size_t j = 0; j + 1 < l_store_verts; ++j) {
      const auto& l_prev = l_pos[l_index_off + 1 + j];
      const auto& l_cur  = l_pos[l_index_off + 2 + j];
      l_total += std::hypot(std::hypot(l_cur.x - l_prev.x, l_cur.y - l_prev.y), l_cur.z - l_prev.z);
    }
    if (l_total > *max_len_) *max_len_ = l_total;
  }
}
void XgenRender::log(const char* in_str) { p_owner->displayInfo(in_str); }
bool XgenRender::get(EBoolAttribute in_attr) const {
  if (in_attr == EBoolAttribute::ClearDescriptionCache) return true;  // 这样才会在运行时渲染
  return false;
}
float XgenRender::get(EFloatAttribute in_attr) const { return 0.f; }
const char* XgenRender::get(EStringAttribute in_attr) const {
  if (in_attr == EStringAttribute::CacheDir) return "xgenCache/";
  if (in_attr == EStringAttribute::RenderCam) return ir_render_cam_.c_str();
  if (in_attr == EStringAttribute::RenderCamFOV) return ir_render_cam_fov_.c_str();
  if (in_attr == EStringAttribute::RenderCamRatio) return ir_render_cam_ratio_.c_str();
  if (in_attr == EStringAttribute::RenderCamXform) return ir_render_cam_xform_.c_str();
  if (in_attr == EStringAttribute::RenderMethod) return "1";

  return "";
}
const float* XgenRender::get(EFloatArrayAttribute) const { return nullptr; }
unsigned XgenRender::getSize(EFloatArrayAttribute) const { return 0; }
const char* XgenRender::getOverride(const char* in_name) const { return ""; }         /// 确切不返回任何的覆盖属性
void XgenRender::getTransform(float in_time, XGenRenderAPI::mat44& out_mat) const {}  /// 先不进行变换
bool XgenRender::getArchiveBoundingBox(const char* in_filename, XGenRenderAPI::bbox& out_bbox) const { return false; }

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

struct palette_warp {
  XgPalette* palette_ptr;
  std::string dag_namespace;
};

struct xgen_abc_export::impl {
  std::vector<palette_warp> palette_v{};
  std::set<std::string> select_des_name{};
  xgen_curve_refit_option refit_opt_{};
  bool measure_length_{false};
  std::map<std::string, double> max_len_map_{};
  std::string create_render_args(const palette_warp& in_, const XgDescription* in_des, const XgPatch* in_patch);
};
xgen_abc_export::xgen_abc_export() : p_i{std::make_unique<impl>()} {}
xgen_abc_export::~xgen_abc_export() = default;
MSyntax xgen_abc_export_syntax() {
  MSyntax syntax;
  syntax.addFlag("-rs", "-resample_step", MSyntax::kDouble);
  syntax.addFlag("-ml", "-measure_length", MSyntax::kNoArg);
  syntax.setObjectType(MSyntax::kSelectionList);
  syntax.useSelectionAsDefault(true);
  return syntax;
}
MStatus xgen_abc_export::doIt(const MArgList& in_arg) {
  parse_args(in_arg);
  try {
    return redoIt();
  } catch (...) {
    displayError(conv::to_ms(boost::current_exception_diagnostic_information()));
    return MS::kFailure;
  }
}
std::string xgen_abc_export::impl::create_render_args(
    const palette_warp& in_, const XgDescription* in_des, const XgPatch* in_patch
) {
  auto l_current_frame = MAnimControl::currentTime();
  auto l_namespace     = in_.dag_namespace;
  std::double_t l_unit_conv{1};  // default cm;
  switch (MDistance::uiUnit()) {
    case MDistance::kInches:
      l_unit_conv = 2.54;
      break;
    case MDistance::kFeet:
      l_unit_conv = 30.48;
      break;
    case MDistance::kYards:
      l_unit_conv = 91.44;
      break;
    case MDistance::kMiles:
      l_unit_conv = 160934.4;
      break;
    case MDistance::kMillimeters:
      l_unit_conv = 0.1;
      break;
    case MDistance::kKilometers:
      l_unit_conv = 100000.0;
      break;
    case MDistance::kMeters:
      l_unit_conv = 100.0;
      break;
    case MDistance::kCentimeters:
    case MDistance::kLast:
    case MDistance::kInvalid:
      break;
  }
  FSys::path l_file_path = maya_file_io::get_current_path();
  l_file_path.replace_extension();
  const auto& l_palette_name  = xgutil::stripNameSpace(in_.palette_ptr->name());
  FSys::path l_geom_file_path = FSys::path{l_file_path.generic_string() + "__" + l_palette_name + ".abc"};

  auto l_str                  = fmt::format(
      "-debug 1 -warning 1 -stats 1{8}{1} -palette {2} -description {3} -patch {4} -frame {5:.6f} "
      "-file {6}__{2}.xgen -geom {7} -fps {9:.6f} -interpolation linear  -motionSamplesLookup 0.0 "
      "-motionSamplesPlacement 0.0 -world {0:.6f};0;0;0;0;{0:.6f};0;0;0;0;{0:.6f};0;0;0;0;1",
      l_unit_conv, l_namespace, xgutil::stripNameSpace(in_.palette_ptr->name()), xgutil::stripNameSpace(in_des->name()),
      xgutil::stripNameSpace(in_patch->name()), l_current_frame.as(MTime::uiUnit()), l_file_path, l_geom_file_path,
      !l_namespace.empty() ? " -nameSpace " : "", details::fps()
  );
  return l_str;
}

struct xgen_render_face {
  std::unique_ptr<XgenRender> main_render{};
  std::unique_ptr<XGenRenderAPI::PatchRenderer> patch_renderer{};
  std::string arg_{};
  std::unique_ptr<XGenRenderAPI::ParallelRenderer> parallel_renderer{};
};

struct xgen_render_des {
  std::shared_ptr<xgen_alembic_out> xgen_alembic_out_ptr_{};
  XgPrimitive* primitive_ptr_{nullptr};
  std::vector<std::unique_ptr<xgen_render_face>> face_list_{};
};
MStatus xgen_abc_export::redoIt() {
  if (p_i->measure_length_) return measure_it();

  std::vector<std::unique_ptr<xgen_render_des>> l_render_list{};
  // 初始化渲染器
  for (auto&& i : p_i->palette_v) {
    auto l_namespace = i.dag_namespace;
    for (auto j = 0; j < i.palette_ptr->numDescriptions(); ++j) {
      auto l_des = i.palette_ptr->description(j);
      if (!p_i->select_des_name.contains(l_des->name())) continue;

      auto& l_des_render = l_render_list.emplace_back(std::make_unique<xgen_render_des>());
      if (!l_des) {
        displayError(
            conv::to_ms(fmt::format("集合 {} 描述 index {} 为空(请刷新xgen预览), 无法解析", i.palette_ptr->name(), j))
        );
        continue;
      }

      auto l_out_path = maya_file_io::work_path(FSys::path{"groom"} / maya_file_io::get_current_path().stem()) /
                        xgutil::stripNameSpace(l_des->name());
      l_out_path.replace_extension(".abc");
      if (auto l_p = l_out_path.parent_path(); !FSys::exists(l_p)) FSys::create_directories(l_p);
      displayInfo(conv::to_ms(fmt::format("导出路径 {}", l_out_path)));
      l_des_render->xgen_alembic_out_ptr_ =
          std::make_shared<xgen_alembic_out>(l_out_path, MAnimControl::currentTime(), p_i->refit_opt_);
      l_des_render->primitive_ptr_ = l_des->activePrimitive();

      BOOST_ASSERT(l_des_render->xgen_alembic_out_ptr_);
      for (auto&& [l_path_name, l_ptr] : l_des->patches()) {
        if (!l_ptr) {
          displayError(
              conv::to_ms(
                  fmt::format(
                      "集合 {} 描述 {} patches {} 为空(请刷新xgen预览), 无法解析", i.palette_ptr->name(), l_des->name(),
                      l_path_name
                  )
              )
          );
          continue;
        }
        auto l_render_         = std::make_unique<xgen_render_face>();
        l_render_->main_render = std::make_unique<XgenRender>(this, l_des_render->xgen_alembic_out_ptr_, l_ptr);
        l_render_->arg_        = p_i->create_render_args(i, l_des, l_ptr);
        l_render_->patch_renderer.reset(
            XGenRenderAPI::PatchRenderer::init(l_render_->main_render.get(), l_render_->arg_.c_str())
        );
        if (!l_render_->patch_renderer) {
          displayError(
              conv::to_ms(
                  fmt::format(
                      "集合 {} 描述 {} patches {} 初始化渲染器失败", i.palette_ptr->name(), l_des->name(), l_path_name
                  )
              )
          );
          continue;
        }
        l_render_->parallel_renderer.reset(XGenRenderAPI::ParallelRenderer::init(l_render_->patch_renderer.get()));
        if (!l_render_->parallel_renderer) {
          displayError(
              conv::to_ms(
                  fmt::format(
                      "集合 {} 描述 {} patches {} 初始化并行渲染器失败", i.palette_ptr->name(), l_des->name(),
                      l_path_name
                  )
              )
          );
          continue;
        }
        XGenRenderAPI::bbox l_sub_bbox{};
        std::uint32_t l_face_id = -1;
        while (l_render_->patch_renderer->nextFace(l_sub_bbox, l_face_id))
          l_render_->parallel_renderer->enqueue(
              XGenRenderAPI::FaceRenderer::init(l_render_->patch_renderer.get(), l_face_id)
          );
        l_des_render->face_list_.push_back(std::move(l_render_));
      }
    }
  }
  if (l_render_list.empty()) return MStatus::kFailure;

  for (auto&& l_list : l_render_list) {
    l_list->xgen_alembic_out_ptr_->write_begin();
    l_list->xgen_alembic_out_ptr_->write_guides_from_primitive(l_list->primitive_ptr_);
    for (auto&& l_r : l_list->face_list_) {
      l_r->parallel_renderer->spawnAndWait();
    }
    l_list->xgen_alembic_out_ptr_->write_end();
  }

  return MStatus::kSuccess;
}

MStatus xgen_abc_export::measure_it() {
  if (p_i->select_des_name.empty()) return MStatus::kSuccess;

  for (auto&& i : p_i->palette_v) {
    for (auto j = 0; j < i.palette_ptr->numDescriptions(); ++j) {
      auto l_des = i.palette_ptr->description(j);
      if (!l_des || !p_i->select_des_name.contains(l_des->name())) continue;

      auto&& l_max_len = p_i->max_len_map_[l_des->name()];

      for (auto&& [l_path_name, l_ptr] : l_des->patches()) {
        if (!l_ptr) continue;
        auto l_arg = p_i->create_render_args(i, l_des, l_ptr);
        auto l_main_render = std::make_unique<XgenRender>(this, l_ptr, &l_max_len);
        auto l_patch_renderer = std::unique_ptr<XGenRenderAPI::PatchRenderer>(
            XGenRenderAPI::PatchRenderer::init(l_main_render.get(), l_arg.c_str())
        );
        if (!l_patch_renderer) continue;
        auto l_parallel_renderer = std::unique_ptr<XGenRenderAPI::ParallelRenderer>(
            XGenRenderAPI::ParallelRenderer::init(l_patch_renderer.get())
        );
        if (!l_parallel_renderer) continue;

        XGenRenderAPI::bbox l_sub_bbox{};
        std::uint32_t l_face_id = -1;
        while (l_patch_renderer->nextFace(l_sub_bbox, l_face_id))
          l_parallel_renderer->enqueue(XGenRenderAPI::FaceRenderer::init(l_patch_renderer.get(), l_face_id));
        l_parallel_renderer->spawnAndWait();
      }
    }
  }

  if (p_i->max_len_map_.empty()) return MStatus::kSuccess;

  MStringArray l_result{};
  for (auto&& [l_name, l_len] : p_i->max_len_map_) {
    displayInfo(conv::to_ms(fmt::format("描述 {} 渲染曲线最大长度 {:.3f}", l_name, l_len)));
    l_result.append(MString{l_name.c_str()});
    l_result.append(MString{fmt::format("{:.3f}", l_len).c_str()});
  }
  setResult(l_result);
  return MStatus::kSuccess;
}

void xgen_abc_export::parse_args(const MArgList& in_arg) {
  MStatus status;
  MArgDatabase const arg_data{syntax(), in_arg, &status};
  maya_chick(status);
  MSelectionList list{};
  maya_chick(arg_data.getObjects(list));
  if (arg_data.isFlagSet("-rs")) p_i->refit_opt_.arc_step_ = arg_data.flagArgumentDouble("-rs", 0);
  if (arg_data.isFlagSet("-ml")) p_i->measure_length_ = true;

  MItSelectionList it_list{list, MFn::kDagNode, &status};
  maya_chick(status);
  std::vector<MDagPath> dag_path_list{};
  for (auto&& i : XgPalette::palettes())
    if (auto l_ptr = XgPalette::palette(i); l_ptr) {
      auto&& l_p = p_i->palette_v.emplace_back(l_ptr, xgutil::objNameSpace(i));
      if (!l_p.dag_namespace.empty()) l_p.dag_namespace.pop_back();
    }

  for (; !it_list.isDone(); it_list.next()) {
    MDagPath l_dag_path{};
    status = it_list.getDagPath(l_dag_path);
    maya_chick(status);
    p_i->select_des_name.emplace(get_node_name(l_dag_path));
    // displayInfo(l_dag_path.fullPathName());
  }
}

MStatus xgen_abc_export::undoIt() { return MStatus::kSuccess; }

}  // namespace doodle::maya_plug

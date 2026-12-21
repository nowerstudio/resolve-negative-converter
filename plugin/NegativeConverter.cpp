// Negative Converter - OpenFX plugin (CPU, float RGBA).
// Converts DSLR-scanned colour negatives to positives. Maths lives in core/negconv_core.h.
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "ofxsImageEffect.h"
#include "ofxsMultiThread.h"
#include "ofxsProcessing.H"

#include "../core/negconv_core.h"

namespace {

const char* kPluginId = "com.nowerstudio.NegativeConverter";

// parameter names
const char* kBasePoint = "basePoint";
const char* kBaseSize = "baseSize";
const char* kSampleBase = "sampleBase";
const char* kBaseColor = "baseColor";
const char* kAnalyze = "analyze";
const char* kLowPct = "lowPct";
const char* kHighPct = "highPct";
const char* kMargin = "margin";
const char* kBlack = "black";
const char* kWhite = "white";
const char* kOffset = "offset";
const char* kMode = "mode";
const char* kContrast = "contrast";
const char* kExposure = "exposure";
const char* kOutput = "output";

////////////////////////////////////////////////////////////////////////////////
class NegativeProcessor : public OFX::ImageProcessor {
 public:
  explicit NegativeProcessor(OFX::ImageEffect& fx) : OFX::ImageProcessor(fx) {}
  void setSrc(OFX::Image* s) { src_ = s; }
  void setParams(const negconv::Params& p) { p_ = p; }

  void multiThreadProcessImages(OfxRectI win) override {
    for (int y = win.y1; y < win.y2; ++y) {
      if (_effect.abort()) break;
      float* dst = static_cast<float*>(_dstImg->getPixelAddress(win.x1, y));
      for (int x = win.x1; x < win.x2; ++x, dst += 4) {
        const float* s = src_ ? static_cast<const float*>(src_->getPixelAddress(x, y)) : nullptr;
        if (!s) { dst[0] = dst[1] = dst[2] = dst[3] = 0.f; continue; }
        float out[3];
        negconv::convertPixel(p_, s, out);
        dst[0] = out[0]; dst[1] = out[1]; dst[2] = out[2]; dst[3] = s[3];
      }
    }
  }

 private:
  OFX::Image* src_ = nullptr;
  negconv::Params p_;
};

////////////////////////////////////////////////////////////////////////////////
class NegativePlugin : public OFX::ImageEffect {
 public:
  explicit NegativePlugin(OfxImageEffectHandle h) : OFX::ImageEffect(h) {
    dstClip_ = fetchClip(kOfxImageEffectOutputClipName);
    srcClip_ = fetchClip(kOfxImageEffectSimpleSourceClipName);
    basePoint_ = fetchDouble2DParam(kBasePoint);
    baseSize_ = fetchIntParam(kBaseSize);
    baseColor_ = fetchRGBParam(kBaseColor);
    lowPct_ = fetchDoubleParam(kLowPct);
    highPct_ = fetchDoubleParam(kHighPct);
    margin_ = fetchDoubleParam(kMargin);
    black_ = fetchDouble3DParam(kBlack);
    white_ = fetchDouble3DParam(kWhite);
    offset_ = fetchDouble3DParam(kOffset);
    mode_ = fetchChoiceParam(kMode);
    contrast_ = fetchDoubleParam(kContrast);
    exposure_ = fetchDoubleParam(kExposure);
    output_ = fetchChoiceParam(kOutput);
  }

  void render(const OFX::RenderArguments& args) override {
    if (dstClip_->getPixelDepth() != OFX::eBitDepthFloat ||
        dstClip_->getPixelComponents() != OFX::ePixelComponentRGBA)
      OFX::throwSuiteStatusException(kOfxStatErrUnsupported);

    std::unique_ptr<OFX::Image> dst(dstClip_->fetchImage(args.time));
    std::unique_ptr<OFX::Image> src(srcClip_->fetchImage(args.time));
    if (!dst) OFX::throwSuiteStatusException(kOfxStatFailed);

    NegativeProcessor proc(*this);
    proc.setDstImg(dst.get());
    proc.setSrc(src.get());
    proc.setRenderWindow(args.renderWindow);
    proc.setParams(readParams(args.time));
    proc.process();
  }

  void changedParam(const OFX::InstanceChangedArgs& args, const std::string& name) override {
    if (name == kSampleBase) sampleBase(args.time);
    else if (name == kAnalyze) analyzeFrame(args.time);
  }

 private:
  negconv::Params readParams(double t) {
    negconv::Params p;
    double r, g, b;
    baseColor_->getValueAtTime(t, r, g, b);
    p.base[0] = (float)r; p.base[1] = (float)g; p.base[2] = (float)b;
    black_->getValueAtTime(t, r, g, b);
    p.black[0] = (float)r; p.black[1] = (float)g; p.black[2] = (float)b;
    white_->getValueAtTime(t, r, g, b);
    p.white[0] = (float)r; p.white[1] = (float)g; p.white[2] = (float)b;
    offset_->getValueAtTime(t, r, g, b);
    p.offset[0] = (float)r; p.offset[1] = (float)g; p.offset[2] = (float)b;
    for (int c = 0; c < 3; ++c)  // guard against a degenerate span (would divide by ~0)
      if (std::abs(p.white[c] - p.black[c]) < 1e-3f) p.white[c] = p.black[c] + 1e-3f;
    mode_->getValueAtTime(t, p.mode);
    output_->getValueAtTime(t, p.output);
    p.contrast = (float)contrast_->getValueAtTime(t);
    p.exposure = (float)exposure_->getValueAtTime(t);
    return p;
  }

  // Sample point (canonical coords) -> pixel coords in the fetched image.
  bool pointToPixel(double t, const OFX::Image& img, int& px, int& py) {
    OfxRectD rod = srcClip_->getRegionOfDefinition(t);
    double sx, sy;
    basePoint_->getValueAtTime(t, sx, sy);
    double w = rod.x2 - rod.x1, h = rod.y2 - rod.y1;
    if (w <= 0 || h <= 0) return false;
    const OfxRectI b = img.getBounds();
    px = b.x1 + (int)((sx - rod.x1) / w * (b.x2 - b.x1));
    py = b.y1 + (int)((sy - rod.y1) / h * (b.y2 - b.y1));
    return true;
  }

  void sampleBase(double t) {
    std::unique_ptr<OFX::Image> src(srcClip_->fetchImage(t));
    if (!src || src->getPixelDepth() != OFX::eBitDepthFloat) {
      sendMessage(OFX::Message::eMessageError, "", "Negative Converter: could not read the source image.");
      return;
    }
    int cx, cy;
    if (!pointToPixel(t, *src, cx, cy)) return;
    const OfxRectI b = src->getBounds();
    int r = std::max(1, baseSize_->getValue() / 2);
    std::vector<float> ch[3];
    for (int y = std::max(cy - r, b.y1); y < std::min(cy + r, b.y2); ++y)
      for (int x = std::max(cx - r, b.x1); x < std::min(cx + r, b.x2); ++x) {
        const float* p = static_cast<const float*>(src->getPixelAddress(x, y));
        if (!p) continue;
        for (int c = 0; c < 3; ++c) ch[c].push_back(p[c]);
      }
    if (ch[0].empty()) {
      sendMessage(OFX::Message::eMessageError, "", "Negative Converter: sample point is outside the image.");
      return;
    }
    double med[3];
    for (int c = 0; c < 3; ++c) {
      auto mid = ch[c].begin() + ch[c].size() / 2;
      std::nth_element(ch[c].begin(), mid, ch[c].end());
      med[c] = *mid;
    }
    baseColor_->setValue(med[0], med[1], med[2]);
  }

  void analyzeFrame(double t) {
    std::unique_ptr<OFX::Image> src(srcClip_->fetchImage(t));
    if (!src || src->getPixelDepth() != OFX::eBitDepthFloat) {
      sendMessage(OFX::Message::eMessageError, "", "Negative Converter: could not read the source image.");
      return;
    }
    negconv::Params p = readParams(t);
    negconv::Analyzer an(p.base);
    const OfxRectI b = src->getBounds();
    double m = margin_->getValue() / 100.0;
    int mx = (int)((b.x2 - b.x1) * m), my = (int)((b.y2 - b.y1) * m);
    for (int y = b.y1 + my; y < b.y2 - my; ++y)
      for (int x = b.x1 + mx; x < b.x2 - mx; ++x) {
        const float* s = static_cast<const float*>(src->getPixelAddress(x, y));
        if (s) an.add(s);
      }
    if (an.count() == 0) return;
    an.finish((float)lowPct_->getValue(), (float)highPct_->getValue(), p);
    black_->setValue(p.black[0], p.black[1], p.black[2]);
    white_->setValue(p.white[0], p.white[1], p.white[2]);
    offset_->setValue(p.offset[0], p.offset[1], p.offset[2]);
  }

  OFX::Clip *dstClip_ = nullptr, *srcClip_ = nullptr;
  OFX::Double2DParam* basePoint_ = nullptr;
  OFX::IntParam* baseSize_ = nullptr;
  OFX::RGBParam* baseColor_ = nullptr;
  OFX::DoubleParam *lowPct_ = nullptr, *highPct_ = nullptr, *margin_ = nullptr;
  OFX::Double3DParam *black_ = nullptr, *white_ = nullptr, *offset_ = nullptr;
  OFX::ChoiceParam *mode_ = nullptr, *output_ = nullptr;
  OFX::DoubleParam *contrast_ = nullptr, *exposure_ = nullptr;
};

////////////////////////////////////////////////////////////////////////////////
using namespace OFX;

mDeclarePluginFactory(NegativePluginFactory, {}, {});

void NegativePluginFactory::describe(ImageEffectDescriptor& desc) {
  desc.setLabels("Negative Converter", "Negative Converter", "Negative Converter");
  desc.setPluginGrouping("Nower Studio");
  desc.setPluginDescription(
      "Converts DSLR-scanned colour negatives to positives: film base sampling, density-based "
      "inversion, auto levels and film-style looks.");
  desc.addSupportedContext(eContextFilter);
  desc.addSupportedContext(eContextGeneral);
  desc.addSupportedBitDepth(eBitDepthFloat);
  desc.setSingleInstance(false);
  desc.setHostFrameThreading(false);
  desc.setSupportsMultiResolution(true);
  desc.setSupportsTiles(false);   // analysis and base sampling need the whole frame
  desc.setTemporalClipAccess(false);
  desc.setRenderTwiceAlways(false);
  desc.setSupportsMultipleClipPARs(false);
}

static GroupParamDescriptor* defGroup(ImageEffectDescriptor& d, PageParamDescriptor* page, const char* name,
                                      const char* label, bool open) {
  GroupParamDescriptor* g = d.defineGroupParam(name);
  g->setLabels(label, label, label);
  g->setOpen(open);
  return g;
}

static void place(PageParamDescriptor* page, ParamDescriptor* p, GroupParamDescriptor* g) {
  if (g) p->setParent(*g);
  page->addChild(*p);
}

void NegativePluginFactory::describeInContext(ImageEffectDescriptor& desc, ContextEnum) {
  ClipDescriptor* src = desc.defineClip(kOfxImageEffectSimpleSourceClipName);
  src->addSupportedComponent(ePixelComponentRGBA);
  src->setSupportsTiles(false);
  ClipDescriptor* dst = desc.defineClip(kOfxImageEffectOutputClipName);
  dst->addSupportedComponent(ePixelComponentRGBA);
  dst->setSupportsTiles(false);

  PageParamDescriptor* page = desc.definePageParam("Controls");

  // --- Film base --------------------------------------------------------------------------
  GroupParamDescriptor* gBase = defGroup(desc, page, "gBase", "Film Base", true);
  page->addChild(*gBase);

  Double2DParamDescriptor* pt = desc.defineDouble2DParam(kBasePoint);
  pt->setLabels("Sample Point", "Sample Point", "Sample Point");
  pt->setHint("Place on the unexposed film border, then press Sample Film Base.");
  pt->setDoubleType(eDoubleTypeXYAbsolute);
  pt->setDefaultCoordinateSystem(eCoordinatesNormalised);
  pt->setDefault(0.02, 0.5);
  pt->setAnimates(false);
  place(page, pt, gBase);

  IntParamDescriptor* sz = desc.defineIntParam(kBaseSize);
  sz->setLabels("Sample Size (px)", "Sample Size (px)", "Sample Size (px)");
  sz->setDefault(20);
  sz->setRange(2, 400);
  sz->setDisplayRange(2, 100);
  place(page, sz, gBase);

  PushButtonParamDescriptor* sb = desc.definePushButtonParam(kSampleBase);
  sb->setLabels("Sample Film Base", "Sample Film Base", "Sample Film Base");
  sb->setHint("Median colour of the patch around the sample point becomes the film base.");
  place(page, sb, gBase);

  RGBParamDescriptor* bc = desc.defineRGBParam(kBaseColor);
  bc->setLabels("Film Base (linear)", "Film Base (linear)", "Film Base (linear)");
  bc->setDefault(0.70, 0.40, 0.25);
  bc->setAnimates(false);
  place(page, bc, gBase);

  // --- Levels -----------------------------------------------------------------------------
  GroupParamDescriptor* gLev = defGroup(desc, page, "gLevels", "Levels", true);
  page->addChild(*gLev);

  PushButtonParamDescriptor* an = desc.definePushButtonParam(kAnalyze);
  an->setLabels("Auto Levels (this frame)", "Auto Levels (this frame)", "Auto Levels (this frame)");
  an->setHint("Analyses the current frame and stores black/white/balance. Tune on one frame, then copy the grade to the rest of the roll.");
  place(page, an, gLev);

  DoubleParamDescriptor* lo = desc.defineDoubleParam(kLowPct);
  lo->setLabels("Black Percentile", "Black Percentile", "Black Percentile");
  lo->setDefault(0.5); lo->setRange(0.0, 20.0); lo->setDisplayRange(0.0, 5.0);
  place(page, lo, gLev);

  DoubleParamDescriptor* hi = desc.defineDoubleParam(kHighPct);
  hi->setLabels("White Percentile", "White Percentile", "White Percentile");
  hi->setDefault(99.5); hi->setRange(80.0, 100.0); hi->setDisplayRange(95.0, 100.0);
  place(page, hi, gLev);

  DoubleParamDescriptor* mg = desc.defineDoubleParam(kMargin);
  mg->setLabels("Analysis Margin (%)", "Analysis Margin (%)", "Analysis Margin (%)");
  mg->setHint("Ignore this much of every edge when analysing, to keep film border and sprocket holes out.");
  mg->setDefault(8.0); mg->setRange(0.0, 40.0); mg->setDisplayRange(0.0, 25.0);
  place(page, mg, gLev);

  struct { const char* name; const char* label; double def; } trip[3] = {
      {kBlack, "Black (density)", 0.0}, {kWhite, "White (density)", 1.0}, {kOffset, "Balance Offset", 0.0}};
  for (auto& t : trip) {
    Double3DParamDescriptor* d = desc.defineDouble3DParam(t.name);
    d->setLabels(t.label, t.label, t.label);
    d->setDefault(t.def, t.def, t.def);
    d->setRange(-5, -5, -5, 5, 5, 5);
    d->setDisplayRange(-1, -1, -1, 3, 3, 3);
    d->setAnimates(false);
    place(page, d, gLev);
  }

  // --- Look -------------------------------------------------------------------------------
  GroupParamDescriptor* gLook = defGroup(desc, page, "gLook", "Look", true);
  page->addChild(*gLook);

  ChoiceParamDescriptor* md = desc.defineChoiceParam(kMode);
  md->setLabels("Mode", "Mode", "Mode");
  md->appendOption("Neutral");
  md->appendOption("Punchy (lab print)");
  md->setDefault(0);
  place(page, md, gLook);

  DoubleParamDescriptor* ct = desc.defineDoubleParam(kContrast);
  ct->setLabels("Contrast", "Contrast", "Contrast");
  ct->setDefault(1.0); ct->setRange(0.1, 4.0); ct->setDisplayRange(0.5, 2.0);
  place(page, ct, gLook);

  DoubleParamDescriptor* ex = desc.defineDoubleParam(kExposure);
  ex->setLabels("Exposure", "Exposure", "Exposure");
  ex->setHint("Shift in normalised log units; roughly +/-0.1 is a third of the tonal range.");
  ex->setDefault(0.0); ex->setRange(-1.0, 1.0); ex->setDisplayRange(-0.5, 0.5);
  place(page, ex, gLook);

  ChoiceParamDescriptor* out = desc.defineChoiceParam(kOutput);
  out->setLabels("Output Encoding", "Output Encoding", "Output Encoding");
  out->setHint("Match your timeline: sRGB for a Rec.709-ish/sRGB pipeline, Linear for a linear working space.");
  out->appendOption("sRGB");
  out->appendOption("Gamma 2.4");
  out->appendOption("Linear");
  out->setDefault(0);
  place(page, out, gLook);
}

ImageEffect* NegativePluginFactory::createInstance(OfxImageEffectHandle h, ContextEnum) {
  return new NegativePlugin(h);
}

}  // namespace

namespace OFX {
namespace Plugin {
void getPluginIDs(OFX::PluginFactoryArray& ids) {
  static NegativePluginFactory p(kPluginId, 0, 1);
  ids.push_back(&p);
}
}  // namespace Plugin
}  // namespace OFX

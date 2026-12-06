#pragma once
#include <memory>
#include <cstddef>
// Call after changing loaded instance topology, baked colours, or a mesh drawn
// with MODEL_IMMUTABLE_MESH. Model loading/freeing also advances this revision.
// Runtime lighting and transforms are tracked separately by the draw cache.
void FrInvalidateStaticInstances();
size_t FrStaticInstanceRevision();
size_t FrFixedLightsRevision();
bool FrPrepareInstanceLighting(const void* owner, const void* matrix, const void* position, short flags);
void FrClearInstanceLighting();
// PC asset reader and Vulkan submission only; camera/menu decisions remain engine code.
class FrontendScene {
  public:
    FrontendScene();
    ~FrontendScene();
    void load(const char* directory, const char* basename = nullptr);
    void draw();
    void clear();
    void bindOriginalWorld(void* world);
    void applyFileLights();
    size_t polygonCount() const;
    size_t instanceCount() const;

  private:
    struct Data;
    std::unique_ptr<Data> data;
};

// Counter-reflect a complete dynamic model assembly in its local right plane.
// Physics and camera/track mirroring remain unchanged; nested scopes restore state.
class FrUnmirrorModelScope {
    float previous[6];
    long wasActive;
  public:
    FrUnmirrorModelScope(const void* matrix, const void* position);
    ~FrUnmirrorModelScope();
    FrUnmirrorModelScope(const FrUnmirrorModelScope&) = delete;
    FrUnmirrorModelScope& operator=(const FrUnmirrorModelScope&) = delete;
};

// Local fade plane shared by all parts of an editor train; restored after drawing.
class FrTrainFadeScope {
    float previous[7], previousOpacity;
    bool previousDepthOnly;
  public:
    FrTrainFadeScope(const void* origin, const void* look, float edge);
    ~FrTrainFadeScope();
    void depthOnly(bool enabled);
};

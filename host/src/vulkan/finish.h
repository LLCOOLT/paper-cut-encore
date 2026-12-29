#pragma once
// The last step of each picture (pce/finish.h): a filter, a page that leaves it, a drawing over it and a shift of its colours, by a compute shader (in
// present.cpp); and the same for a display with high dynamic range.

#include <memory>
#include <mutex>

#include "commands.h"
#include "pce/finish.h"
#include "renderer.h"

namespace pce {
namespace vk {

class Finisher {
public:
    /**
     * The picture to show instead of `crop` of `texture`, which becomes the whole of the new one; `texture` itself when
     * there is nothing to do. The renderer's lock is held, and no commands are being recorded.
     */
    Texture* Finish(Texture* texture, Region* crop);
    /** `texture` if it has this size, else a new one. */
    static Ref<Texture> RemakeFor(const Ref<Texture>& texture, uint32_t width, uint32_t height);
    /** The picture for a window with high dynamic range (Presenter::HDR_*), in the same way. */
    Texture* ToHdr(Texture* texture, Region* crop, bool isPq, float white, float boost);
    /**
     * With two eyes: keeps the left one's finished picture and returns null, and returns the right one's put together with
     * it. Without: `texture` itself.
     */
    Texture* PutTogether(Texture* texture, Region* crop);
    void Destroy();
    /** What is shown in the bars beside the picture, or null. To be called as Finish is. */
    Texture* GetSides();
    /**
     * A blurred `crop` of `texture` in the size of the window, its row 0 at the top, for behind the picture; `sides` are laid over
     * its left and right `sideWidth` pixels, if there are any. Null: it couldn't be made. To be called as Finish is.
     */
    Texture* Blur(Texture* texture, const Region& crop, Texture* sides, uint32_t width, uint32_t height, int32_t sideWidth);
    /** `sides` over a picture of the window's size. */
    Texture* DrawSides(Texture* behind, Texture* sides, uint32_t width, uint32_t height, int32_t sideWidth);

    /**
     * The same as Finish and PutTogether for a picture at `time` (0 to 1) of the way from the game's last but one to its last: with what
     * those were finished with, and without a trace in what the next one of the game's gets. Null: the first of two eyes.
     */
    Texture* FinishBetween(Texture* texture, Region* crop, int eye, float time);
    /** The eye the game draws now; 0 without Stereo 3D. */
    static int GetEye();
    /** Whether each picture is made of two: two eyes, or two players' views. */
    static bool HasTwoViews();

    /** The drawing over the whole window, or null. To be called as Finish is. */
    Texture* GetWindowDrawing();
    /** `drawing` over a picture of the window, both with their row 0 at the top; null: it couldn't be made. */
    Texture* DrawOverWindow(Texture* window, Texture* drawing, uint32_t width, uint32_t height);

    /** What pce/finish.h was told last. The setters have a lock of their own: they may not wait for a submission. */
    static void SetDrawing(gfx::Picture drawing);
    static void SetSideDrawing(gfx::Picture drawing);
    static void SetWindowDrawing(int width, int height, std::vector<gfx::WindowPart> parts);
    static void SetEye(gfx::Stereo stereo, int eye);
    static bool TakeOther(gfx::Picture* out);
    static void SetMatrix(const float* matrix);
    static void SetFilter(gfx::Filter filter, float strength);
    static void SetPhotoLook(const gfx::PhotoLook* look);
    static void SetSmoothEdges(bool isOn);
    static void KeepPicture();
    static void SetPage(gfx::Page page, float progress);

private:
    /** A shader that makes one picture of another. */
    struct Pass {
        bool hasFailed = false;
        std::unique_ptr<ShaderModule> module;
        VkPipeline pipeline = VK_NULL_HANDLE;
    };
    bool Prepare(Pass* pass, const uint32_t* first, const uint32_t* last);
    /** Runs it over `size`; `over` and `page` may be null. False when one of the pictures can't be seen by a shader. */
    bool Run(const Pass& pass, Texture* from, Texture* over, Texture* page, Texture* to, const Region& size, const void* constants, uint32_t bytes);

    /** Has `drawing` in `texture` for the commands that are recorded next. */
    void Upload(Ref<Texture>* texture, const gfx::Picture& drawing, const char* name);

    Pass m_Finish, m_ToHdr, m_Stereo;
    Pass m_Bars;
    Ref<Texture> m_Blurred[2], m_Background;
    /** What the last two pictures of each eye were finished with. */
    struct Kept {
        bool isUsed = false;
        alignas(8) uint8_t constants[128] = {};
    };
    Kept m_Kept[2][2];
    int m_NewKept[2] = {};
    Ref<Texture> m_BetweenResults[2], m_BetweenLeft, m_BetweenBoth;
    Region m_BetweenLeftCrop = {};
    /** Both eyes in one picture. */
    Texture* Join(Texture* left, const Region& leftCrop, Texture* right, const Region& from, Ref<Texture>* both, Region* crop);
    VkDescriptorSetLayout m_SetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_Layout = VK_NULL_HANDLE;
    Ref<Texture> m_Results[2];  // for each eye
    Ref<Texture> m_Left, m_Both;
    Region m_LeftCrop = {};
    Ref<Texture> m_Drawing, m_HdrResult, m_Sides;
    bool m_HasDrawing = false, m_HasSides = false;
    Ref<Texture> m_WindowDrawing, m_WindowResult;

    /** Has `texture` read back half as large for TakeOtherPicture, some frames later. */
    void KeepOther(Texture* texture, const Region& crop);
    struct OtherRead {
        Buffer buffer;
        uint64_t serial = 0;  // 0: free
        int width = 0, height = 0;
    };
    OtherRead m_OtherReads[3];
    Ref<Texture> m_Other;

    /** Copies the picture of the frame before into m_Page. */
    void Keep();
    Ref<Texture> m_Last, m_Page;  // the game's picture of the frame before, and the kept one
    Region m_LastCrop = {}, m_PageCrop = {};
};

}  // namespace vk
}  // namespace pce

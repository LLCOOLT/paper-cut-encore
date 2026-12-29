// The pictures of a film: VP9 through libvpx.

#include <string.h>

#include <algorithm>
#include <thread>

#include "codec.h"
extern "C" {
#include "vpx/vp8dx.h"
#include "vpx/vpx_decoder.h"
}

namespace movie {
namespace {

class Pictures : public Codec {
public:
    explicit Pictures(const Track& track) : m_Width(track.info.width), m_Height(track.info.height) { Open(); }
    ~Pictures() override { Close(); }

    bool IsOpen() const { return m_IsOpen; }
    size_t GetOutputSize() const override { return static_cast<size_t>(m_Width) * m_Height * 3 / 2; }

    void Take(const uint8_t* data, size_t size, int64_t time, bool isLate) override {
        if (!m_IsOpen) {
            return;
        }
        if (isLate != m_IsLate) {
            // Without the filter over the blocks' edges the picture is a little harder, and much sooner there.
            m_IsLate = isLate;
            vpx_codec_control(&m_Codec, VP9_SET_SKIP_LOOP_FILTER, isLate ? 1 : 0);
        }
        m_Time = time;
        m_Iterator = nullptr;
        m_Image = nullptr;
        // A damaged picture is left out; the next whole one puts everything right.
        if (vpx_codec_decode(&m_Codec, data, static_cast<unsigned>(size), nullptr, 0) == VPX_CODEC_OK) {
            Next();
        }
    }

    bool IsReady() override { return m_Image != nullptr; }

    size_t Give(uint8_t* to, int64_t* time) override {
        const vpx_image_t& image = *m_Image;
        for (int y = 0; y < m_Height; y++) {
            memcpy(to + static_cast<size_t>(y) * m_Width, image.planes[VPX_PLANE_Y] + static_cast<ptrdiff_t>(y) * image.stride[VPX_PLANE_Y],
                   m_Width);
        }
        uint8_t* colors = to + static_cast<size_t>(m_Width) * m_Height;
        for (int y = 0; y < m_Height / 2; y++) {
            const uint8_t* u = image.planes[VPX_PLANE_U] + static_cast<ptrdiff_t>(y) * image.stride[VPX_PLANE_U];
            const uint8_t* v = image.planes[VPX_PLANE_V] + static_cast<ptrdiff_t>(y) * image.stride[VPX_PLANE_V];
            uint8_t* line = colors + static_cast<size_t>(y) * m_Width;
            for (int x = 0; x < m_Width / 2; x++) {
                line[2 * x] = u[x];
                line[2 * x + 1] = v[x];
            }
        }
        *time = m_Time;
        Next();
        return GetOutputSize();
    }

    void Reset() override {
        Close();
        Open();
    }

private:
    void Open() {
        // Half of the processor at most: the game, its sound and the drawing go on beside it.
        vpx_codec_dec_cfg_t config = {};
#ifdef VPX_THREADS  // (tests/sdk_movie)
        config.threads = VPX_THREADS;
#else
        config.threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) / 2, 1, 4);
#endif
        m_IsOpen = vpx_codec_dec_init(&m_Codec, vpx_codec_vp9_dx(), &config, 0) == VPX_CODEC_OK;
        if (m_IsOpen) {
            vpx_codec_control(&m_Codec, VP9D_SET_ROW_MT, 1);
        }
        m_IsLate = false;
        m_Image = nullptr;
    }
    void Close() {
        if (m_IsOpen) {
            vpx_codec_destroy(&m_Codec);
            m_IsOpen = false;
        }
    }
    /** The next picture of the sample, if it has the size that the game made its textures for. */
    void Next() {
        do {
            m_Image = vpx_codec_get_frame(&m_Codec, &m_Iterator);
        } while (m_Image != nullptr && (m_Image->fmt != VPX_IMG_FMT_I420 || static_cast<int>(m_Image->d_w) != m_Width ||
                                        static_cast<int>(m_Image->d_h) != m_Height));
    }

    const int m_Width, m_Height;
    vpx_codec_ctx_t m_Codec = {};
    vpx_codec_iter_t m_Iterator = nullptr;
    const vpx_image_t* m_Image = nullptr;
    int64_t m_Time = 0;
    bool m_IsOpen = false, m_IsLate = false;
};

}  // namespace

std::unique_ptr<Codec> MakePictures(const Track& track) {
    std::unique_ptr<Pictures> pictures(new Pictures(track));
    return pictures->IsOpen() ? std::move(pictures) : nullptr;
}

}  // namespace movie

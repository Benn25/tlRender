// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the tlRender project.

#include <tlRender/Timeline/FrameSignature.h>

#include <half.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace tl
{
    namespace
    {
        const int gridW = 32;
        const int gridH = 18;
        // Pixels read in each cell, a side.
        const int cellSamples = 3;

        enum class Format
        {
            UInt,
            Float
        };

        float toUnit(const uint8_t* p, int bytes, Format format)
        {
            float out = 0.F;
            if (Format::UInt == format)
            {
                switch (bytes)
                {
                case 1: out = p[0] / 255.F; break;
                case 2: { uint16_t v; std::memcpy(&v, p, 2); out = v / 65535.F; break; }
                case 4: { uint32_t v; std::memcpy(&v, p, 4); out = static_cast<float>(v / 4294967295.0); break; }
                default: break;
                }
            }
            else
            {
                float v = 0.F;
                switch (bytes)
                {
                case 2: { half h; std::memcpy(&h, p, 2); v = h; break; }
                case 4: std::memcpy(&v, p, 4); break;
                default: break;
                }
                // Scene-linear: compressed, so a picture's highlights do
                // not decide alone how far apart two frames are.
                v = std::isfinite(v) ? std::max(0.F, v) : 0.F;
                out = v / (1.F + v);
            }
            return out;
        }
    }

    std::vector<float> getFrameSignature(const ftk::Image& image)
    {
        std::vector<float> out;
        const ftk::ImageInfo& info = image.getInfo();
        const int w = info.size.w;
        const int h = info.size.h;
        const uint8_t* data = image.getData();
        if (w <= 0 || h <= 0 || !data)
            return out;

        // How the pixels are laid out: interleaved channels, or planes of
        // which the first is read (the brightness of YUV), or RGB planes.
        int channels = 0;
        int bytes = 0;
        Format format = Format::UInt;
        bool planar = false;
        int planes = 1;
        switch (info.type)
        {
        case ftk::ImageType::L_U8: channels = 1; bytes = 1; break;
        case ftk::ImageType::L_U16: channels = 1; bytes = 2; break;
        case ftk::ImageType::L_U32: channels = 1; bytes = 4; break;
        case ftk::ImageType::L_F16: channels = 1; bytes = 2; format = Format::Float; break;
        case ftk::ImageType::L_F32: channels = 1; bytes = 4; format = Format::Float; break;
        case ftk::ImageType::LA_U8: channels = 2; bytes = 1; break;
        case ftk::ImageType::LA_U16: channels = 2; bytes = 2; break;
        case ftk::ImageType::LA_U32: channels = 2; bytes = 4; break;
        case ftk::ImageType::LA_F16: channels = 2; bytes = 2; format = Format::Float; break;
        case ftk::ImageType::LA_F32: channels = 2; bytes = 4; format = Format::Float; break;
        case ftk::ImageType::RGB_U8: channels = 3; bytes = 1; break;
        case ftk::ImageType::RGB_U16: channels = 3; bytes = 2; break;
        case ftk::ImageType::RGB_U32: channels = 3; bytes = 4; break;
        case ftk::ImageType::RGB_F16: channels = 3; bytes = 2; format = Format::Float; break;
        case ftk::ImageType::RGB_F32: channels = 3; bytes = 4; format = Format::Float; break;
        case ftk::ImageType::RGBA_U8: channels = 4; bytes = 1; break;
        case ftk::ImageType::RGBA_U16: channels = 4; bytes = 2; break;
        case ftk::ImageType::RGBA_U32: channels = 4; bytes = 4; break;
        case ftk::ImageType::RGBA_F16: channels = 4; bytes = 2; format = Format::Float; break;
        case ftk::ImageType::RGBA_F32: channels = 4; bytes = 4; format = Format::Float; break;
        case ftk::ImageType::YUV_420P_U8:
        case ftk::ImageType::YUV_422P_U8:
        case ftk::ImageType::YUV_444P_U8:
        case ftk::ImageType::YUV_420SP_U8:
            channels = 1; bytes = 1; planar = true; break;
        case ftk::ImageType::YUV_420P_U16:
        case ftk::ImageType::YUV_422P_U16:
        case ftk::ImageType::YUV_444P_U16:
        case ftk::ImageType::YUV_420SP_U16:
            channels = 1; bytes = 2; planar = true; break;
        case ftk::ImageType::RGB_F16_P:
            channels = 1; bytes = 2; format = Format::Float; planar = true; planes = 3; break;
        default: return out;
        }

        // The color channels read: not alpha, which says nothing of a cut.
        const int colors = channels >= 3 ? 3 : 1;
        const int alignment = std::max(1, info.layout.alignment);
        size_t rowBytes = static_cast<size_t>(w) * (planar ? 1 : channels) * bytes;
        if (!planar)
        {
            rowBytes = (rowBytes + alignment - 1) / alignment * alignment;
        }
        const size_t planeBytes = static_cast<size_t>(w) * h * bytes;
        if ((planar ? planeBytes * planes : rowBytes * h) > image.getByteCount())
            return out;

        const int valuesPerCell = planar ? planes : colors;
        out.resize(static_cast<size_t>(gridW) * gridH * valuesPerCell, 0.F);
        const float weight = 1.F / (cellSamples * cellSamples);
        for (int gy = 0; gy < gridH; ++gy)
        {
            for (int gx = 0; gx < gridW; ++gx)
            {
                float* cell = out.data() + (static_cast<size_t>(gy) * gridW + gx) * valuesPerCell;
                for (int sy = 0; sy < cellSamples; ++sy)
                {
                    const int y = std::min(h - 1, static_cast<int>(
                        (gy + (sy + .5F) / cellSamples) * h / gridH));
                    for (int sx = 0; sx < cellSamples; ++sx)
                    {
                        const int x = std::min(w - 1, static_cast<int>(
                            (gx + (sx + .5F) / cellSamples) * w / gridW));
                        if (planar)
                        {
                            for (int c = 0; c < planes; ++c)
                            {
                                const uint8_t* p = data + c * planeBytes +
                                    static_cast<size_t>(y) * w * bytes +
                                    static_cast<size_t>(x) * bytes;
                                cell[c] += toUnit(p, bytes, format) * weight;
                            }
                        }
                        else
                        {
                            const uint8_t* p = data + y * rowBytes +
                                static_cast<size_t>(x) * channels * bytes;
                            for (int c = 0; c < colors; ++c)
                            {
                                cell[c] += toUnit(p + c * bytes, bytes, format) * weight;
                            }
                        }
                    }
                }
            }
        }
        return out;
    }

    float getSignatureDistance(
        const std::vector<float>& a,
        const std::vector<float>& b)
    {
        if (a.empty() || a.size() != b.size())
            return 0.F;
        double sum = 0.0;
        for (size_t i = 0; i < a.size(); ++i)
        {
            sum += std::abs(a[i] - b[i]);
        }
        return static_cast<float>(sum / a.size());
    }
}

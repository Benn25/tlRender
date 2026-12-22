// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the tlRender project.

#pragma once

#include <tlRender/Timeline/Export.h>

#include <ftk/Core/Image.h>

#include <vector>

namespace tl
{
    //! A frame's signature: a tiny picture of it, a grid of 32 by 18
    //! averages of its color (its brightness for YUV), each between zero and
    //! one -- floating point values are compressed, so that a highlight
    //! does not outweigh the rest of the picture. Two frames of the same shot
    //! are close; across a cut they are far apart. Taken from the image in
    //! memory, a few thousand pixels: a fraction of a millisecond against
    //! the milliseconds a frame takes to read. Empty for an image type it
    //! does not read.
    TL_TIMELINE_API std::vector<float> getFrameSignature(const ftk::Image&);

    //! The distance between two signatures of the same file, between zero
    //! and one: the mean of the differences. Zero when they cannot be
    //! compared.
    TL_TIMELINE_API float getSignatureDistance(
        const std::vector<float>&,
        const std::vector<float>&);
}

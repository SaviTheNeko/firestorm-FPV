/**
 * @file fsfloaterfpvcamera.h
 * @brief Separate camera view rendered from an attached "fpv_camera" object.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Phoenix Firestorm Viewer Source Code
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#ifndef FS_FLOATERFPVCAMERA_H
#define FS_FLOATERFPVCAMERA_H

#include "llfloater.h"
#include "llrendertarget.h"
#include "pipeline.h"

class LLCamera;
class LLTextBox;
class LLViewerObject;
class LLVOAvatar;

// Window showing a second camera. The camera sits on the object attached to
// the own avatar whose inventory name is "fpv_camera" (looking along its +X
// axis, +Z up), and only the own avatar plus the single nearest avatar within
// FSFPVCameraNearbyRange metres are rendered into it.
class FSFloaterFPVCamera : public LLFloater
{
public:
    FSFloaterFPVCamera(const LLSD& key);
    ~FSFloaterFPVCamera() override;

    bool postBuild() override;
    void draw() override;
    void onClose(bool app_quitting) override;

    // Called once per frame from display(), before the main scene renders.
    static void renderAll();

private:
    void renderView();
    void renderPass(LLViewerObject* camera_object, LLVOAvatar* nearby_avatar, bool include_self, LLRenderTarget& out);
    void renderScene(LLViewerObject* camera_object, LLVOAvatar* nearby_avatar, bool include_self);
    bool allocateTargets(U32 width, U32 height);
    void releaseTargets();
    void setStatus(const std::string& status_name);

    static LLViewerObject* findCameraObject();
    static LLVOAvatar* findNearbyAvatar();
    static void markAvatarVisible(LLVOAvatar* avatar, LLViewerObject* skip_object, LLCamera& camera);

    LLView*     mViewPanel{ nullptr };
    LLTextBox*  mStatusText{ nullptr };
    std::string mStatusName;

    LLPipeline::RenderTargetPack mRT;   // deferred buffers for the camera pass
    LLRenderTarget               mOutput; // tonemapped result drawn in the window
    LLRenderTarget               mOutputBase; // same without the own avatar, used when it is faded
    U32                          mAllocWidth{ 0 };
    U32                          mAllocHeight{ 0 };
    S32                          mAllocShadowDetail{ -1 };
    bool                         mHasImage{ false };
};

#endif // FS_FLOATERFPVCAMERA_H

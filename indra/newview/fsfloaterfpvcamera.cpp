/**
 * @file fsfloaterfpvcamera.cpp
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

#include "llviewerprecompiledheaders.h"

#include "fsfloaterfpvcamera.h"

#include "llagent.h"
#include "llagentcamera.h"
#include "llcontrolavatar.h"
#include "llenvironment.h"
#include "llfloaterreg.h"
#include "llinventorymodel.h"
#include "llrender2dutils.h"
#include "llspatialpartition.h"
#include "lltextbox.h"
#include "llviewercamera.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "llviewerjointattachment.h"
#include "llviewerobject.h"
#include "llviewershadermgr.h"
#include "llviewerwindow.h"
#include "llvoavatarself.h"

extern bool gCubeSnapshot;
extern bool gSnapshot;
extern bool gTeleportDisplay;
void display_update_camera();

static const std::string FPV_CAMERA_OBJECT_NAME("fpv_camera");
static const std::string FPV_CAMERA_FLOATER_NAME("fs_fpv_camera");

FSFloaterFPVCamera::FSFloaterFPVCamera(const LLSD& key)
:   LLFloater(key)
{
}

FSFloaterFPVCamera::~FSFloaterFPVCamera()
{
    releaseTargets();
}

bool FSFloaterFPVCamera::postBuild()
{
    mViewPanel = getChild<LLView>("camera_view");
    mStatusText = getChild<LLTextBox>("status_text");
    setStatus("status_no_camera");
    return true;
}

void FSFloaterFPVCamera::onClose(bool app_quitting)
{
    releaseTargets();
    LLFloater::onClose(app_quitting);
}

void FSFloaterFPVCamera::setStatus(const std::string& status_name)
{
    if (status_name == mStatusName)
    {
        return;
    }
    mStatusName = status_name;

    if (mStatusText)
    {
        if (status_name.empty())
        {
            mStatusText->setVisible(false);
        }
        else
        {
            mStatusText->setText(getString(status_name));
            mStatusText->setVisible(true);
        }
    }
}

void FSFloaterFPVCamera::draw()
{
    LLFloater::draw();

    if (!mViewPanel || isMinimized())
    {
        return;
    }

    const LLRect& rect = mViewPanel->getRect();
    if (mHasImage && mOutput.isComplete())
    {
        // the alpha channel carries glow, draw the image opaque
        static LLCachedControl<F32> self_alpha(gSavedSettings, "FSFPVCameraSelfAlpha", 1.f);
        const F32 alpha = llclamp((F32)self_alpha, 0.f, 1.f);
        LLGLDisable blend(GL_BLEND);
        if (alpha >= 1.f)
        {
            gl_draw_scaled_target(rect.mLeft, rect.mBottom, rect.getWidth(), rect.getHeight(), &mOutput);
        }
        else
        {
            // the scene without the own avatar, with the own avatar faded over it
            if (mOutputBase.isComplete())
            {
                gl_draw_scaled_target(rect.mLeft, rect.mBottom, rect.getWidth(), rect.getHeight(), &mOutputBase);
            }
            else
            {
                gl_rect_2d(rect, LLColor4::black, true);
            }
            if (alpha > 0.f)
            {
                LLGLEnable blend_on(GL_BLEND);
                gl_draw_scaled_target(rect.mLeft, rect.mBottom, rect.getWidth(), rect.getHeight(), &mOutput, LLColor4(1.f, 1.f, 1.f, alpha));
            }
        }
    }
    else
    {
        gl_rect_2d(rect, LLColor4::black, true);
    }

    // keep the status line above the image
    if (mStatusText && mStatusText->getVisible())
    {
        drawChild(mStatusText);
    }
}

// static
void FSFloaterFPVCamera::renderAll()
{
    FSFloaterFPVCamera* floater = LLFloaterReg::findTypedInstance<FSFloaterFPVCamera>(FPV_CAMERA_FLOATER_NAME);
    if (floater && floater->getVisible() && !floater->isMinimized())
    {
        floater->renderView();
    }
}

// static
LLViewerObject* FSFloaterFPVCamera::findCameraObject()
{
    if (!isAgentAvatarValid())
    {
        return nullptr;
    }

    for (const auto& [index, attachment] : gAgentAvatarp->mAttachmentPoints)
    {
        if (!attachment || attachment->getIsHUDAttachment())
        {
            continue;
        }

        for (const LLPointer<LLViewerObject>& object : attachment->mAttachedObjects)
        {
            if (object.isNull() || object->isDead() || object->mDrawable.isNull())
            {
                continue;
            }

            // viewer objects don't carry their names, the attachment's inventory item does
            const LLViewerInventoryItem* item = gInventory.getItem(object->getAttachmentItemID());
            if (item && LLStringUtil::compareInsensitive(item->getName(), FPV_CAMERA_OBJECT_NAME) == 0)
            {
                return object.get();
            }
        }
    }

    return nullptr;
}

// static
LLVOAvatar* FSFloaterFPVCamera::findNearbyAvatar()
{
    if (!isAgentAvatarValid())
    {
        return nullptr;
    }

    static LLCachedControl<F32> nearby_range(gSavedSettings, "FSFPVCameraNearbyRange", 3.f);
    const F32 range = llmax(0.f, (F32)nearby_range);
    F32 best_dist_sq = range * range;
    LLVOAvatar* best = nullptr;

    const LLVector3 self_pos = gAgentAvatarp->getRenderPosition();
    for (LLCharacter* character : LLCharacter::sInstances)
    {
        LLVOAvatar* avatar = (LLVOAvatar*)character;
        if (!avatar || avatar == gAgentAvatarp || avatar->isDead() || avatar->isUIAvatar() || avatar->isControlAvatar() ||
            avatar->mDrawable.isNull())
        {
            continue;
        }

        const F32 dist_sq = dist_vec_squared(avatar->getRenderPosition(), self_pos);
        if (dist_sq <= best_dist_sq)
        {
            best_dist_sq = dist_sq;
            best = avatar;
        }
    }

    return best;
}

// static
void FSFloaterFPVCamera::markAvatarVisible(LLVOAvatar* avatar, LLViewerObject* skip_object, LLCamera& camera)
{
    if (!avatar || avatar->isDead() || avatar->mDrawable.isNull())
    {
        return;
    }

    // the body first: attachments of avatars not visible this frame are skipped by the bridge
    gPipeline.markVisible(avatar->mDrawable, camera);

    for (const auto& [index, attachment] : avatar->mAttachmentPoints)
    {
        if (!attachment || attachment->getIsHUDAttachment())
        {
            continue;
        }

        for (const LLPointer<LLViewerObject>& object : attachment->mAttachedObjects)
        {
            if (object.isNull() || object.get() == skip_object || object->isDead() || object->mDrawable.isNull())
            {
                continue;
            }

            // animesh attachments are skinned to their own control avatar, which must be visible too
            if (LLControlAvatar* control_avatar = object->getControlAvatar())
            {
                if (!control_avatar->isDead() && control_avatar->mDrawable.notNull())
                {
                    gPipeline.markVisible(control_avatar->mDrawable, camera);
                }
            }

            // the const LLPointer only hands out const pointers, markVisible needs mutable ones
            LLDrawable* drawable = object->mDrawable.get();
            if (LLSpatialBridge* bridge = drawable->getSpatialBridge())
            {
                gPipeline.markVisible(bridge, camera);
            }
        }
    }
}

bool FSFloaterFPVCamera::allocateTargets(U32 width, U32 height)
{
    const S32 shadow_detail = LLPipeline::RenderShadowDetail;
    if (mRT.screen.isComplete() && mOutput.isComplete() && mOutputBase.isComplete() &&
        mAllocWidth == width && mAllocHeight == height && mAllocShadowDetail == shadow_detail)
    {
        return true;
    }

    releaseTargets();

    // allocate like the probe render targets: gCubeSnapshot skips the main-view-only buffers
    LLPipeline::RenderTargetPack* saved_rt = gPipeline.mRT;
    gPipeline.mRT = &mRT;
    gCubeSnapshot = true;
    bool success = gPipeline.allocateScreenBufferInternal(width, height);
    gCubeSnapshot = false;
    gPipeline.mRT = saved_rt;

    success = success && mOutput.allocate(width, height, GL_RGBA) && mOutputBase.allocate(width, height, GL_RGBA);
    if (!success)
    {
        LL_WARNS("FPVCamera") << "Could not allocate " << width << "x" << height << " render targets" << LL_ENDL;
        releaseTargets();
        return false;
    }

    mAllocWidth = width;
    mAllocHeight = height;
    mAllocShadowDetail = shadow_detail;
    return true;
}

void FSFloaterFPVCamera::releaseTargets()
{
    mRT.screen.release();
    mRT.deferredScreen.release();
    mRT.deferredLight.release();
    for (U32 i = 0; i < 4; i++)
    {
        mRT.shadow[i].release();
    }
    mRT.width = mRT.height = 0;
    mOutput.release();
    mOutputBase.release();

    mAllocWidth = mAllocHeight = 0;
    mAllocShadowDetail = -1;
    mHasImage = false;
}

void FSFloaterFPVCamera::renderView()
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_DISPLAY;
    LL_PROFILE_GPU_ZONE("FPV camera view");

    mHasImage = false;

    if (!LLPipeline::sRenderDeferred || !mViewPanel || gSnapshot || gCubeSnapshot || gTeleportDisplay || !isAgentAvatarValid())
    {
        return;
    }

    LLViewerObject* camera_object = findCameraObject();
    if (!camera_object)
    {
        setStatus("status_no_camera");
        return;
    }
    setStatus(LLStringUtil::null);

    const LLRect& view_rect = mViewPanel->getRect();
    const LLVector2& ui_scale = LLUI::getScaleFactor();
    const U32 width = llclamp(ll_round((F32)view_rect.getWidth() * ui_scale.mV[VX]), 16, 2048);
    const U32 height = llclamp(ll_round((F32)view_rect.getHeight() * ui_scale.mV[VY]), 16, 2048);
    if (!allocateTargets(width, height))
    {
        return;
    }

    LLVOAvatar* nearby_avatar = findNearbyAvatar();

    // save the main view state, same as LLViewerWindow::cubeSnapshot()
    LLViewerCamera* camera = LLViewerCamera::getInstance();
    LLViewerCamera saved_camera = *camera;
    glm::mat4 saved_proj = get_current_projection();
    glm::mat4 saved_mod = get_current_modelview();
    LLRect saved_world_rect = gViewerWindow->getWorldViewRectRaw();
    S32 saved_occlusion = LLPipeline::sUseOcclusion;
    bool saved_radiance_pass = gPipeline.mReflectionMapManager.isRadiancePass();

    LLPipeline::sUseOcclusion = 0; // occlusion data belongs to the main camera
    gPipeline.mReflectionMapManager.mRadiancePass = true; // full sky and lighting, not the probe irradiance pass

    static LLCachedControl<F32> fov_degrees(gSavedSettings, "FSFPVCameraFOV", 60.f);
    camera->setAspect((F32)width / (F32)height); // aspect first to avoid clamping the vertical FoV
    camera->setViewNoBroadcast(llclamp((F32)fov_degrees, 10.f, 120.f) * DEG_TO_RAD);
    camera->setOrigin(camera_object->getRenderPosition());
    camera->setAxes(camera_object->getRenderRotation()); // looks along the object's +X, +Z is up
    camera->setNear(0.05f);

    gViewerWindow->setWorldViewRectRaw(LLRect(0, height, width, 0));
    gPipeline.mRT = &mRT;

    static LLCachedControl<F32> self_alpha(gSavedSettings, "FSFPVCameraSelfAlpha", 1.f);
    const F32 alpha = llclamp((F32)self_alpha, 0.f, 1.f);

    // below full opacity the scene is rendered twice, without and with the own avatar,
    // and the two images are blended in draw()
    if (alpha < 1.f)
    {
        renderPass(camera_object, nearby_avatar, false, mOutputBase);
    }
    if (alpha > 0.f)
    {
        renderPass(camera_object, nearby_avatar, true, mOutput);
    }

    // restore the main view
    gPipeline.resetDrawOrders();
    gViewerWindow->setWorldViewRectRaw(saved_world_rect);
    *camera = saved_camera;
    set_current_modelview(saved_mod);
    set_current_projection(saved_proj);
    gViewerWindow->setup3DViewport();
    gPipeline.mReflectionMapManager.mRadiancePass = saved_radiance_pass;
    LLPipeline::sUseOcclusion = saved_occlusion;

    mHasImage = true;
}

void FSFloaterFPVCamera::renderPass(LLViewerObject* camera_object, LLVOAvatar* nearby_avatar, bool include_self, LLRenderTarget& out)
{
    gPipeline.mRT = &mRT;

    gPipeline.pushRenderTypeMask();
    // hide the world, only avatars and their attachments are marked visible below;
    // CONTROL_AV stays on for animesh worn by them (world animesh is never marked visible)
    gPipeline.clearRenderTypeMask(
        LLPipeline::RENDER_TYPE_SKY,
        LLPipeline::RENDER_TYPE_WL_SKY,
        LLPipeline::RENDER_TYPE_TERRAIN,
        LLPipeline::RENDER_TYPE_GRASS,
        LLPipeline::RENDER_TYPE_TREE,
        LLPipeline::RENDER_TYPE_VOIDWATER,
        LLPipeline::RENDER_TYPE_WATER,
        LLPipeline::RENDER_TYPE_PASS_GRASS,
        LLPipeline::RENDER_TYPE_HUD,
        LLPipeline::RENDER_TYPE_PARTICLES,
        LLPipeline::RENDER_TYPE_CLOUDS,
        LLPipeline::RENDER_TYPE_HUD_PARTICLES,
        LLPipeline::END_RENDER_TYPES);

    // own head and head attachments are hidden in mouselook, show them to this camera
    LLPipeline::sFPVCameraRender = true;

    gCubeSnapshot = true;
    renderScene(camera_object, nearby_avatar, include_self);
    gCubeSnapshot = false;

    LLPipeline::sFPVCameraRender = false;
    gAgentAvatarp->updateAttachmentVisibility(gAgentCamera.getCameraMode());

    gPipeline.popRenderTypeMask();
    gPipeline.mRT = &gPipeline.mMainRT;

    {
        LLGLDisable blend(GL_BLEND);
        LLGLDisable cull(GL_CULL_FACE);
        LLGLDepthTest depth(GL_FALSE, GL_FALSE);
        gGL.setColorMask(true, true);
        gPipeline.tonemap(&mRT.screen, &out, true);
    }

    // the alpha channel carries glow; make it opaque so the window can fade the image with a plain alpha
    out.bindTarget();
    gGL.setColorMask(false, true);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    gGL.setColorMask(true, true);
    out.flush();
}

void FSFloaterFPVCamera::renderScene(LLViewerObject* camera_object, LLVOAvatar* nearby_avatar, bool include_self)
{
    // derived from display_cube_face(), with a hand picked visible set instead of a full cull
    LLViewerCamera* camera = LLViewerCamera::getInstance();

    LLGLSDefault gls_default;
    LLGLDepthTest gls_depth(GL_TRUE, GL_TRUE, GL_LEQUAL);

    LLVertexBuffer::unbind();
    gPipeline.disableLights();
    gPipeline.mBackfaceCull = true;
    gViewerWindow->setup3DViewport();

    display_update_camera();
    LLEnvironment::instance().update(camera);

    LLSpatialGroup::sNoDelete = true;
    LLViewerCamera::sCurCameraID = LLViewerCamera::CAMERA_WORLD;
    LLPipeline::sUnderWaterRender = camera->cameraUnderWater();

    gGL.setColorMask(true, true);
    glClearColor(0.f, 0.f, 0.f, 0.f);

    static LLCachedControl<bool> fpv_camera_shadows(gSavedSettings, "FSFPVCameraShadows", false);
    if (fpv_camera_shadows && LLPipeline::RenderShadowDetail > 0)
    {
        gPipeline.generateSunShadow(*camera);
    }
    else
    {
        // empty shadow maps: lit everywhere instead of sampling the main view's shadows
        for (U32 i = 0; i < 4; i++)
        {
            if (mRT.shadow[i].isComplete())
            {
                mRT.shadow[i].bindTarget();
                mRT.shadow[i].clear();
                mRT.shadow[i].flush();
            }
        }
    }

    // after the shadow pass, it restores the mouselook attachment visibility
    gAgentAvatarp->updateAttachmentVisibility(CAMERA_MODE_THIRD_PERSON);

    LLViewerCamera::sCurCameraID = LLViewerCamera::CAMERA_WORLD;
    gViewerWindow->setup3DViewport();
    glClear(GL_DEPTH_BUFFER_BIT);

    static LLCullResult result;
    result.clear();
    gPipeline.grabReferences(result);

    if (include_self)
    {
        markAvatarVisible(gAgentAvatarp, camera_object, *camera);
    }
    markAvatarVisible(nearby_avatar, nullptr, *camera);

    gPipeline.stateSort(*camera, result);

    gGL.setColorMask(true, true);
    gPipeline.mRT->deferredScreen.bindTarget();
    glClearColor(0.f, 0.f, 0.f, 0.f);
    gPipeline.mRT->deferredScreen.clear();

    gPipeline.renderGeomDeferred(*camera);

    gPipeline.mRT->deferredScreen.flush();

    gPipeline.renderDeferredLighting();

    LLPipeline::sUnderWaterRender = false;
    LLSpatialGroup::sNoDelete = false;
    gPipeline.clearReferences();
}

#include "Base/ViewBase.hpp"
#include "DataModel/DataModel.hpp"
#include "DataModel/Game.hpp"
#include "DataModel/RenderSettingsItem.hpp"
#include "DataModel/Workspace.hpp"
#include "DataModel/Camera.hpp"
#include "DataModel/UserInputService.hpp"
#include "Utility/AyaService.hpp"
#include "Xml/SerializerV2.hpp"

#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <jni.h>

#include <algorithm>
#include <fstream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>

namespace
{
std::mutex rendererMutex;
std::unique_ptr<Aya::ViewBase> gameView;
std::unique_ptr<Aya::SecurePlayerGame> game;
ANativeWindow* nativeWindow = nullptr;
Aya::OSContext osContext;
bool gameRuntimeInitialized = false;
bool viewPluginsInitialized = false;
jlong lastFrameTimeNanos = 0;

void ensureGameRuntime()
{
    if (!gameRuntimeInitialized)
    {
        Aya::Game::globalInit(false);
        gameRuntimeInitialized = true;
    }
}

void maybeExitGameRuntime()
{
    if (gameRuntimeInitialized && !game && !gameView)
    {
        Aya::Game::globalExit();
        gameRuntimeInitialized = false;
    }
}

void destroyGameView()
{
    if (gameView && game && game->getDataModel())
    {
        boost::shared_ptr<Aya::DataModel> dataModel = game->getDataModel();
        Aya::DataModel::LegacyLock dataLock(dataModel, Aya::DataModelJob::Write);
        gameView->bindWorkspace(boost::shared_ptr<Aya::DataModel>());
    }
    gameView.reset();
    if (viewPluginsInitialized)
    {
        Aya::ViewBase::ShutdownPluginModules();
        viewPluginsInitialized = false;
    }
}

void bindGameToView()
{
    if (!gameView || !game)
        return;

    boost::shared_ptr<Aya::DataModel> dataModel = game->getDataModel();
    if (!dataModel)
        throw std::runtime_error("Aya could not create its game data model");

    Aya::DataModel::LegacyLock dataLock(dataModel, Aya::DataModelJob::Write);
    gameView->bindWorkspace(dataModel);
    gameView->buildGui();
}
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_aya_mobile_AyaActivity_nativeCreateRenderer(JNIEnv* env, jclass, jobject surface)
{
    std::lock_guard<std::mutex> lock(rendererMutex);
    destroyGameView();
    if (nativeWindow)
    {
        ANativeWindow_release(nativeWindow);
        nativeWindow = nullptr;
    }
    if (!surface)
        return JNI_FALSE;

    nativeWindow = ANativeWindow_fromSurface(env, surface);
    if (!nativeWindow)
        return JNI_FALSE;

    try
    {
        ensureGameRuntime();
        osContext.hWnd = nativeWindow;
        osContext.display = nullptr;
        osContext.width = ANativeWindow_getWidth(nativeWindow);
        osContext.height = ANativeWindow_getHeight(nativeWindow);

        Aya::ViewBase::InitPluginModules();
        viewPluginsInitialized = true;
        gameView.reset(Aya::ViewBase::CreateView(Aya::CRenderSettings::OpenGL, &osContext,
            &CRenderSettingsItem::singleton()));
        if (!gameView)
            throw std::runtime_error("Aya could not create its OpenGL scene view");

        gameView->initResources();
        if (game)
            bindGameToView();
        return JNI_TRUE;
    }
    catch (...)
    {
        gameView.reset();
        if (viewPluginsInitialized)
        {
            Aya::ViewBase::ShutdownPluginModules();
            viewPluginsInitialized = false;
        }
        ANativeWindow_release(nativeWindow);
        nativeWindow = nullptr;
        maybeExitGameRuntime();
        return JNI_FALSE;
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_aya_mobile_AyaActivity_nativeResizeRenderer(JNIEnv*, jclass, jint width, jint height)
{
    std::lock_guard<std::mutex> lock(rendererMutex);
    if (gameView && width > 0 && height > 0)
    {
        osContext.width = width;
        osContext.height = height;
        gameView->getVisualEngine()->resize(width, height);
        gameView->onResize(width, height);
    }
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_aya_mobile_AyaActivity_nativeOpenPlace(JNIEnv* env, jclass, jstring javaPath)
{
    const char* chars = javaPath ? env->GetStringUTFChars(javaPath, nullptr) : nullptr;
    if (!chars)
        return env->NewStringUTF("No place file path was provided");

    const std::string path(chars);
    env->ReleaseStringUTFChars(javaPath, chars);

    try
    {
        std::lock_guard<std::mutex> lock(rendererMutex);
        std::ifstream stream(path.c_str(), std::ios::in | std::ios::binary);
        if (!stream)
            throw std::runtime_error("Could not read the selected place file");

        ensureGameRuntime();
        if (game)
        {
            if (gameView && game->getDataModel())
            {
                boost::shared_ptr<Aya::DataModel> oldDataModel = game->getDataModel();
                Aya::DataModel::LegacyLock dataLock(oldDataModel, Aya::DataModelJob::Write);
                gameView->bindWorkspace(boost::shared_ptr<Aya::DataModel>());
            }
            game->shutdown();
            game.reset();
        }
        game.reset(new Aya::SecurePlayerGame(nullptr, "https://www.roblox.com", false, false,
            Aya::GameBasicSettings::VERSION_2016));

        boost::shared_ptr<Aya::DataModel> dataModel = game->getDataModel();
        if (!dataModel)
            throw std::runtime_error("Aya could not create its game data model");

        {
            Aya::DataModel::LegacyLock dataLock(dataModel, Aya::DataModelJob::Write);
            if (Aya::AyaService* service = Aya::ServiceProvider::create<Aya::AyaService>(dataModel.get()))
                service->shouldShowCorescripts = true;
            if (Aya::UserInputService* input = dataModel->find<Aya::UserInputService>())
                input->setTouchEnabled(true);
            SerializerV2 serializer;
            serializer.load(stream, dataModel.get());
        }
        bindGameToView();
        return env->NewStringUTF("");
    }
    catch (const std::exception& error)
    {
        return env->NewStringUTF(error.what());
    }
    catch (...)
    {
        return env->NewStringUTF("Unknown error while loading the place file");
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_aya_mobile_AyaActivity_nativeTouch(JNIEnv*, jclass, jfloat deltaX, jfloat deltaY, jfloat zoomFactor)
{
    std::lock_guard<std::mutex> lock(rendererMutex);
    if (!game || !game->getDataModel())
        return;

    boost::shared_ptr<Aya::DataModel> dataModel = game->getDataModel();
    Aya::DataModel::LegacyLock dataLock(dataModel, Aya::DataModelJob::Write);
    Aya::Workspace* workspace = dataModel->getWorkspace();
    Aya::Camera* camera = workspace ? workspace->getCamera() : nullptr;
    if (!camera)
        return;

    if (deltaX != 0.0f || deltaY != 0.0f)
        camera->onMousePan(Aya::Vector2(deltaX, deltaY));
    if (zoomFactor > 0.0f && zoomFactor != 1.0f)
        camera->zoom((zoomFactor - 1.0f) * -12.0f);
}

extern "C" JNIEXPORT void JNICALL
Java_com_aya_mobile_AyaActivity_nativeShutdownGame(JNIEnv*, jclass)
{
    std::lock_guard<std::mutex> lock(rendererMutex);
    if (game)
    {
        if (gameView && game->getDataModel())
        {
            boost::shared_ptr<Aya::DataModel> oldDataModel = game->getDataModel();
            Aya::DataModel::LegacyLock dataLock(oldDataModel, Aya::DataModelJob::Write);
            gameView->bindWorkspace(boost::shared_ptr<Aya::DataModel>());
        }
        game->shutdown();
        game.reset();
    }
    maybeExitGameRuntime();
}

extern "C" JNIEXPORT void JNICALL
Java_com_aya_mobile_AyaActivity_nativeRenderFrame(JNIEnv*, jclass, jlong frameTimeNanos)
{
    std::lock_guard<std::mutex> lock(rendererMutex);
    if (!gameView || !game || !game->getDataModel())
        return;
    try
    {
        boost::shared_ptr<Aya::DataModel> dataModel = game->getDataModel();
        double deltaSeconds = 1.0 / 60.0;
        if (lastFrameTimeNanos > 0 && frameTimeNanos > lastFrameTimeNanos)
            deltaSeconds = std::min(0.1, (frameTimeNanos - lastFrameTimeNanos) / 1000000000.0);
        lastFrameTimeNanos = frameTimeNanos;

        Aya::DataModel::scoped_write_request writeRequest(dataModel.get());
        dataModel->renderStep(static_cast<float>(deltaSeconds));
        gameView->render(nullptr, 0.0);
    }
    catch (...)
    {
        // Keep a transient frame failure from unwinding through the JNI boundary.
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_aya_mobile_AyaActivity_nativeDestroyRenderer(JNIEnv*, jclass)
{
    std::lock_guard<std::mutex> lock(rendererMutex);
    destroyGameView();
    if (nativeWindow)
    {
        ANativeWindow_release(nativeWindow);
        nativeWindow = nullptr;
    }
    osContext = Aya::OSContext();
    lastFrameTimeNanos = 0;
    maybeExitGameRuntime();
}

#define SDL_MAIN_USE_CALLBACKS 1

#include "AudioPlayer.h"
#include "Defer.h"
#include "Game.h"
#include "Input.h"
#include "Renderer.h"
#include "WebGpu.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_timer.h>

namespace
{

struct App
{
    static constexpr const char* const kWindowTitle = "Graveyard Shift";
    static constexpr int kWindowWidth = 1024;
    static constexpr int kWindowHeight = 768;

    // Logical width of the display in pixels
    static constexpr uint32_t kLogicalDisplayWidth = kWindowWidth * 3 / 2;

    // Logical height of the display in pixels
    static constexpr uint32_t kLogicalDisplayHeight = kWindowHeight * 3 / 2;

    /// Number of pixels along each axis of a cell.
    static constexpr uint32_t kCellPixelsPerSide = 64;

    /// Number of tiles along each axis in of a tile sheet.
    static constexpr uint32_t kSheetTilesPerSide = 1;

    App() = default;
    App(const App&) = delete;
    App& operator=(const App&) = delete;
    App(App&&) = delete;
    App& operator=(App&&) = delete;

    ~App()
    {
        if(Window)
        {
            SDL_DestroyWindow(Window);
        }
    }

    enum class Stage
    {
        None,
        InitializingWebGpu,
        WebGpuReady,
        Running,
        Stopped
    };

    Result<> Update();

    bool IsStopped() const { return m_Stage == Stage::Stopped; }

    Result<> Run();

    SDL_Window* Window = nullptr;
    WebGpu WebGpu;
    Input Input;
    std::optional<Game> Game;

    Stage m_Stage = Stage::None;

    static std::optional<App> m_App;
};

std::optional<App> App::m_App;

Result<>
App::Update()
{
    // If we exit due to error then set the stage to Stopped.
    auto stopRunning = GG_DEFER
    {
        m_Stage = Stage::Stopped;
    };

    float value{};
    if(Input.IsTriggered(Input::ActionId::Quit, value))
    {
        m_Stage = Stage::Stopped;
    }

    // Call every frame to catch device lost.
    GG_CHECK(WebGpu.Update());

    switch(m_Stage)
    {
        case Stage::None:
            break;
        case Stage::InitializingWebGpu:
            GG_CHECK(WebGpu.Update(), "Failed to update WebGpu");

            if(WebGpu.IsReady())
            {
                m_Stage = Stage::WebGpuReady;
            }
            break;
        case Stage::WebGpuReady:
        {
            const Renderer::Params rendererParams //
                {
                    .LogicalDisplayWidth = kLogicalDisplayWidth,
                    .LogicalDisplayHeight = kLogicalDisplayHeight,
                    .CellPixelsPerSide = kCellPixelsPerSide,
                    .SheetTilesPerSide = kSheetTilesPerSide,
                };

            auto rendererResult = Renderer::Create(rendererParams, WebGpu);
            GG_CHECKB(rendererResult, "Failed to create renderer");

            auto audioPlayerResult = AudioPlayer::Create();
            GG_CHECKB(audioPlayerResult, "Failed to create audio player");

            std::unique_ptr<Renderer> renderer =
                std::make_unique<Renderer>(std::move(*rendererResult));
            std::unique_ptr<AudioPlayer> audioPlayer =
                std::make_unique<AudioPlayer>(std::move(*audioPlayerResult));

            auto gameResult = Game::Create(Input, std::move(renderer), std::move(audioPlayer));
            GG_CHECKB(gameResult, "Failed to create game");

            Game.emplace(std::move(*gameResult));

            GG_CHECKB(Game->Begin(), "Failed to begin game");

            m_Stage = Stage::Running;
        }
        break;

        case Stage::Running:
            GG_CHECK(Run(), "Failed to run app");
            break;

        case Stage::Stopped:
            break;
    }

    stopRunning.cancel();

    return Result<>::Ok;
}

Result<>
App::Run()
{
    static uint64_t ms = SDL_GetTicks();

    const uint64_t curMs = SDL_GetTicks();
    const uint64_t deltaMs = curMs - ms;
    ms = curMs;
    const float deltaSec = static_cast<float>(deltaMs) / 1000.0f;

    GG_CHECKB(Game, "Game is not initialized");

    GG_CHECKB(Game->Tick(deltaSec), "Failed to tick game");

    if(Game->IsLevelLoaded())
    {
        GG_CHECKB(Game->GetRenderer().Render(Game->GetLevel()), "Failed to render level");

        GG_CHECKB(WebGpu.Present(), "Failed to present");
    }

    return Result<>::Ok;
}

} // namespace

SDL_AppResult
SDL_AppInit(void** appstate, int, char**)
{
    SDL_SetLogPriorities(SDL_LOG_PRIORITY_TRACE);

    *appstate = nullptr;
    if(!GG_VERIFYB(SDL_Init(SDL_INIT_VIDEO)))
    {
        GG_ERROR("SDL_Init failed: {}", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    App::m_App.emplace();

    App::m_App->Window = SDL_CreateWindow(App::kWindowTitle,
        App::kWindowWidth,
        App::kWindowHeight,
        SDL_WINDOW_RESIZABLE);

    if(!GG_VERIFYB(App::m_App->Window))
    {
        GG_ERROR("Window creation failed: {}", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    if(!App::m_App->WebGpu.Start(App::m_App->Window))
    {
        return SDL_APP_FAILURE;
    }

    App::m_App->m_Stage = App::Stage::InitializingWebGpu;

    *appstate = &App::m_App.value();
    return SDL_APP_CONTINUE;
}

SDL_AppResult
SDL_AppEvent(void* appstate, SDL_Event* event)
{
    App& game = *static_cast<App*>(appstate);
    switch(event->type)
    {
        case SDL_EVENT_QUIT:
            game.Input.TriggerAction(Input::ActionId::Quit, 1);
            break;
        case SDL_EVENT_KEY_DOWN:
            game.Input.TriggerKey(event->key.scancode, Input::Trigger::Pressed);
            break;
        case SDL_EVENT_KEY_UP:
            game.Input.TriggerKey(event->key.scancode, Input::Trigger::Released);
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            game.Input.TriggerMouseButton(event->button.button, Input::Trigger::Pressed);
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            game.Input.TriggerMouseButton(event->button.button, Input::Trigger::Released);
            break;
        default:
            break;
    }

    return SDL_APP_CONTINUE;
}

SDL_AppResult
SDL_AppIterate(void* appstate)
{
    App& app = *static_cast<App*>(appstate);

    if(!app.Update())
    {
        return SDL_APP_FAILURE;
    }

    if(app.IsStopped())
    {
        return SDL_APP_SUCCESS;
    }

    return SDL_APP_CONTINUE;
}

void
SDL_AppQuit(void* /*appstate*/, SDL_AppResult)
{
    // Destroy the renderer and window before shutting down SDL, including on failure.
    App::m_App.reset();
    // SDL calls SDL_Quit after this callback returns.
}

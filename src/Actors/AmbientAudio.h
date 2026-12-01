#pragma once

#include "AudioPlayer.h"
#include "EntityId.h"
#include "Result.h"
#include "Timer.h"

class Game;
class AudioClip;

class AmbientAudio
{
public:
    AmbientAudio() = delete;
    ~AmbientAudio() = default;
    AmbientAudio(const AmbientAudio&) = delete;
    AmbientAudio& operator=(const AmbientAudio&) = delete;
    AmbientAudio(AmbientAudio&&) = default;
    AmbientAudio& operator=(AmbientAudio&&) = default;

    static Result<AmbientAudio> Create(Game& game);

    Result<> Tick(const float deltaTime, Game& game);

    Result<> OnDespawn(Game& game);

    EntityId GetEntityId() const { return m_EntityId; }

private:
    struct AudioClips
    {
        const AudioClip* Crickets{};
        const AudioClip* Crow[2]{};
        const AudioClip* Owl[3]{};
        const AudioClip* Wolf[4]{};
        const AudioClip* Peacock[2]{};
        const AudioClip* Dog[1]{};
        const AudioClip* Rooster[1]{};
    };

    explicit AmbientAudio(const AudioClips& audioClips);

    Result<> PlayRooster(Game& game);

    EntityId m_EntityId{ EntityId::NextId() };

    AudioClips m_AudioClips;

    // Crickets are played on a loop. We need to keep track of the track ID
    // so we can stop it when we're destroyed.
    AudioPlayer::TrackId m_CricketsTrackId;

    CountdownTimer m_CrowTimer;
    CountdownTimer m_OwlTimer;
    CountdownTimer m_WolfTimer;
    CountdownTimer m_PeacockTimer;
    CountdownTimer m_DogTimer;

    bool m_PlayedRooster{ false };
};
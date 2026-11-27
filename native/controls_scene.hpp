#pragma once
#include "avatar.hpp"
#include "pause_menu.hpp"
#include "dungeon_light.hpp"
#include <memory>
#include <span>

namespace vesper::vr {
enum class SoundPriority { Background, Normal, Foreground };
struct SoundEvent {std::string path; iron::Vec3 position; float gain=1; SoundPriority priority=SoundPriority::Normal;};
inline constexpr size_t combatEffectBatch=5,playerEffectBatch=6,meleeCueBatch=7,menuBatch=8;
using SceneBatches=std::array<iron::WorldMesh,menuBatch+1>;
class ControlsScene {
public:
    explicit ControlsScene(const std::filesystem::path& root);
    ~ControlsScene();
    void frame(float dt,hands::Pose stageHead,const std::array<hands::Input,2>& inputs,bool menuDown);
    void trackingLost();
    std::vector<SoundEvent> takeSounds();
    std::string soundBed() const;
    bool soundPaused() const;
    bool soundMuted() const;
    float soundGain() const;
    MenuAction takeMenuAction();
    void menuFeedback(std::string text);
    void finishRoomSetup();
    void startDungeon(uint32_t seed,float width,float depth,int chamber=0,
                      std::optional<LampKind> startingLamp=LampKind::WatchBeam,bool expanded=false);
    void resizeDungeon(float width,float depth);
    bool inDungeon() const;
    int chamber() const;
    bool dungeonComplete() const;
    const char* districtName() const;
    std::vector<iron::Vec3> physicalRoute() const;
    hands::Pose worldView(hands::Pose stageEye) const;
    const DungeonLighting* lighting() const;
    const iron::WorldMesh* architecture() const;
    std::span<const DungeonFixture> architectureFixtures() const;
    uint64_t geometryRevision() const;
    iron::Vec3 offset() const;
    const SceneBatches& batches() const;
    Json checkpoint() const;
    void restore(const Json& checkpoint);
    // The spatial interaction fixture observes the same placed targets used for drawing.
    bool backpackOpen() const;
    iron::Vec3 slotPosition(int slot) const;
    iron::Vec3 dollPosition(BodyPart part) const;
    iron::Vec3 dollHolsterPosition(int hand) const;
    iron::Vec3 lanternHookPosition() const;
    iron::Vec3 hipPosition(int hand) const;
    iron::Vec3 shoulderPosition(int hand) const;
    int targetHealth() const;
    int residentInjury() const;
    std::optional<iron::Vec3> chestLatch() const;
    bool residentPresent() const;
    iron::Vec3 residentCenter() const;
    int targetGuard() const;
private:
    struct State;
    std::unique_ptr<State> state;
};
}

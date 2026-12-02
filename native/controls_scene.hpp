#pragma once
#include "avatar.hpp"
#include "ammunition.hpp"
#include "pause_menu.hpp"
#include "dungeon_light.hpp"
#include "rhythm_game.hpp"
#include <memory>
#include <span>
#include <string_view>

namespace vesper::dungeon { class DungeonLayout; }
namespace vesper::vr {
enum class SoundPriority { Background, Normal, Foreground };
struct HostileProjectile {iron::Vec3 position; bool catchable;};
struct SoundEvent {std::string path; iron::Vec3 position; float gain=1; SoundPriority priority=SoundPriority::Normal;};
inline constexpr size_t wardBatch=0,armourBatch=1,flatBatch=2,skinBatch=3,sackBatch=4;
inline constexpr size_t modelBatch(std::string_view path){
    if(path.starts_with("armour/assets/"))return armourBatch;
    if(path=="player/arms.glb")return skinBatch;
    if(path=="player/trail-sack.glb")return sackBatch;
    return wardBatch;
}
inline constexpr size_t combatEffectBatch=5,playerEffectBatch=6,retroEffectBatch=7,meleeCueBatch=8,menuBatch=9,phantomWallBatch=10,playerRuneBatch=11,playerHeldBatch=12;
using SceneBatches=std::array<iron::WorldMesh,playerHeldBatch+1>;
struct PhysicalRoom;
struct LookingGlass;
struct DungeonArt;
class ControlsArt;
class ControlsScene {
public:
    explicit ControlsScene(const std::filesystem::path& root);
    ~ControlsScene();
    void frame(float dt,hands::Pose stageHead,const std::array<hands::Input,2>& inputs,bool menuDown);
    void trackingLost();
    std::vector<SoundEvent> takeSounds();
    std::string soundBed() const;
    bool menuOpen() const;
    bool soundPaused() const;
    bool soundMuted() const;
    void setRhythmEnabled(bool enabled);
    void setNocteMode(int mode);
    int nocteMode() const;
    rhythm::Playback rhythmPlayback() const;
    std::vector<iron::Vec3> rhythmFlankCenters() const;
    bool rhythmCombatActive() const;
    float worldTimeScale() const;
    float worldDesaturate() const;
    bool phantomWallsLocked() const;
    float phantomWallAlpha() const;
    int sentenceActiveAttacker() const;
    int sentenceComboTarget() const;
    int sentenceComboHits() const;
    bool sentenceCueActive() const;
    // Transient launch override; does not alter the saved graphics preference.
    const ControlsArt& modelArt() const;
    float soundGain() const;
    MenuAction takeMenuAction();
    void menuFeedback(std::string text);
    void finishRoomSetup();
    void startDungeon(uint32_t seed,float width,float depth,int chamber=0,
                      std::optional<LampKind> startingLamp=LampKind::WatchBeam,bool expanded=false);
    void startNavigation(uint32_t seed,float width,float depth,int chamber=0);
    void navigationFrame(float dt,hands::Pose head,const std::array<hands::Input,2>& inputs);
#ifndef __ANDROID__
    void previewSpecial(std::string_view name);
    void previewFlankRecovery();
#endif
    const dungeon::DungeonLayout* navigationLayout() const;
    void resizeDungeon(float width,float depth);
    void setPhysicalRoom(const PhysicalRoom& room,iron::Vec3 stageCenter);
    void clearPhysicalRoom();
    bool inDungeon() const;
    int chamber() const;
    bool dungeonComplete() const;
    const char* districtName() const;
    std::vector<iron::Vec3> physicalRoute() const;
    hands::Pose worldView(hands::Pose stageEye) const;
    const DungeonLighting* lighting() const;
    const LookingGlass* lookingGlass() const;
    const iron::WorldMesh* architecture() const;
    const DungeonArt* architectureArt() const;
    std::span<const DungeonFixture> architectureFixtures() const;
    uint64_t geometryRevision() const;
    iron::Vec3 offset() const;
    const SceneBatches& batches() const;
    const std::map<std::string,iron::WorldMesh>& relicBatches() const;
    const std::map<std::string,std::vector<iron::Vec3>>& relicNormals() const;
    Json checkpoint() const;
    void restore(const Json& checkpoint);
    // The spatial interaction fixture observes the same placed targets used for drawing.
    bool backpackOpen() const;
    iron::Vec3 slotPosition(int slot) const;
    iron::Vec3 dollPosition(BodyPart part) const;
    iron::Vec3 dollHolsterPosition(int hand) const;
    iron::Vec3 ammoPocketPosition(Ammo type) const;
    iron::Vec3 grimoirePosition() const;
    iron::Vec3 lanternHookPosition() const;
    iron::Vec3 hipPosition(int hand) const;
    iron::Vec3 shoulderPosition(int hand) const;
    iron::Vec3 skinCondition() const;
    int targetHealth() const;
    int residentInjury() const;
    std::optional<iron::Vec3> chestLatch() const;
    std::vector<HostileProjectile> hostileProjectiles() const;
    bool residentPresent() const;
    iron::Vec3 residentCenter() const;
    int targetGuard() const;
private:
    struct State;
    std::unique_ptr<State> state;
};
}

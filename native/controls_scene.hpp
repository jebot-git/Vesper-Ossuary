#pragma once
#include "avatar.hpp"
#include "ammunition.hpp"
#include "pause_menu.hpp"
#include "dungeon_light.hpp"
#include <memory>
#include <span>
#include <string_view>

namespace vesper::dungeon { class DungeonLayout; }
namespace vesper::vr {
enum class SoundPriority { Background, Normal, Foreground };
struct AudioTrackState {
    std::string audio, nextAudio;
    double position = 0, rate = 1, gain = 0;
    bool active = false;
};
enum class HostileProjectileStyle : uint8_t {
    Bile = 0,
    BloodSplat = 1,
    Acid = 2,
    RangedWeapon = 3,
    Magic = 4,
};
struct HostileProjectile {
    iron::Vec3 position;
    bool catchable = false;
    HostileProjectileStyle style = HostileProjectileStyle::Magic;
};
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
    void setSurgicalEnabled(bool enabled);
    bool surgicalCombatEnabled() const;
    bool surgicalEncounterActive() const;
    float surgicalZoneIntegrity(int slot, int zone) const;
    bool surgicalZoneSevered(int slot, int zone) const;
    std::optional<iron::Vec3> surgicalZoneWorldPos(int slot, int zone) const;
    bool surgicalEnemyDisarmed(int slot = 0) const;
    bool surgicalEnemyCrippled(int slot = 0) const;
    bool surgicalEnemyCoreRuptured(int slot = 0) const;
    size_t surgicalDetachedPartsCount() const;
    int surgicalSeverCount() const;
    AudioTrackState rhythmPlayback() const;
    size_t ejectedBrassCount() const;
    float worldTimeScale() const;
    float worldDesaturate() const;
    bool ladderGripping() const;
    float ladderLift() const;
    bool ladderFarSide() const;
    bool elevatorActive() const;
    bool elevatorAboard() const;
    bool elevatorMoving() const;
    float elevatorDeckY() const;
    float elevatorTravelSpanM() const;
    bool callElevator(bool toUpper);
    bool dropFalling() const;
    float dropVisualOffsetM() const;
    int dropLandingCount() const;
    float lastDropLandingM() const;
    float gravityWellAngleRad() const;
    bool gravityWellActive() const;
    float gravityWorldRollRad() const;
    iron::Vec3 gravityWorldRollAxis() const;
    iron::Vec3 gravityWorldRollAnchor() const;
    bool gravityShiftCueActive() const;
    size_t roomDecorationCount() const;
    std::optional<iron::Vec3> roomDecorationCenter(size_t index) const;
    std::string roomDecorationId(size_t index) const;
    bool roomDecorationShattered(size_t index) const;
    float roomDecorationFrame(size_t index) const;
    float roomCeilingY(iron::Vec3 at) const;
    std::vector<iron::Vec3> currentRoomGroundLootPositions() const;
    bool rifleLeverLockedOpen(int hand) const;
    float rifleLeverProgress(int hand) const;
    bool rifleTriggerBlocked(int hand) const;
    std::optional<iron::Vec3> rifleGlyphMountWorld(int hand) const;
    std::optional<iron::Vec3> rifleLoadPortWorld(int hand) const;
    std::optional<iron::Vec3> weaponSupportGripWorld(int hand) const;
    std::optional<iron::Vec3> heldWeaponHiltWorld(int hand) const;
    std::optional<iron::Vec3> heldWeaponTipWorld(int hand) const;
    float heldWeaponBladeFlexM(int hand) const;
    bool mimicActive() const;
    std::optional<iron::Vec3> mimicCenterWorld() const;
    int mimicHealth() const;
    int parryCount() const;
    int dodgeCount() const;
    bool bulletTimeActive() const;
    bool counterOpeningActive(int slot = 0) const;
    bool attackingLimbTelegraphActive(int slot = -1) const;
    bool enemyWallAnchored(int slot = 0) const;
    float enemyDistanceToSolidWall(int slot = 0) const;
    float jumpVaultLiftM() const;
    int activeEnemyCount() const;
    int swarmEnemyCount() const;
    int pursuingEnemyCount() const;
    std::vector<iron::Vec3> pursuingEnemyPositions() const;
    std::optional<iron::Vec3> gateToRoomCenter(int destRoom) const;
    int visibleVistaEnemyCount() const;
    std::vector<iron::Vec3> visibleVistaEnemyCenters() const;
    int aggroedVistaEnemyCount() const;
    std::optional<int> vistaEnemyHealth(size_t index) const;
    int rangedShotsFiredCount() const;
    int activeRangedWindupCount() const;
    uint32_t dungeonSeed() const;
    bool allGroundLootInsideNavigablePlayspace() const;
    bool enemyBurning(int slot = 0) const;
    int enemyTrapHitsTotal() const;
    bool enemyCrawling(int slot = 0) const;
    float enemyCrawlRollRad(int slot = 0) const;
    float enemyFootY(int slot = 0) const;
    bool windowBreakInTriggered() const;
    bool brokenWindowGeometryActive() const;
    float windowAmbushChanceForCurrentRoom() const;
    bool triggerWindowBreakInAmbush();
    bool windowAmbushBreaching() const;
    std::optional<iron::Vec3> windowAmbushPosition() const;
    std::optional<iron::Vec3> windowAmbushLandingPosition() const;
    int heldWeaponDurability(int hand) const;
    int decorationDropCount() const;
    bool enemyEngagedWithPlayer(int slot) const;
    size_t renderedWeakPointMarkerCount(int slot = -1) const;
    size_t activeDismembermentGuideCount(int slot = -1) const;
    bool dismembermentGuidesInFov(int slot = 0) const;
    float dismembermentGuideFovHalfAngleDeg() const;
    int combatDirectDamageTaken() const;
    int combatPoisonDamageTaken() const;
    static void drawThematicEnemyProjectile(iron::WorldMesh& mesh, iron::Vec3 at, iron::Vec3 velocity,
                                            float diameter, float age, HostileProjectileStyle style,
                                            bool catchable = false, iron::Vec3 towardViewer = {});
    static void drawThematicProjectileImpact(iron::WorldMesh& mesh, iron::Vec3 at, iron::Vec3 axis,
                                             float age, float duration, HostileProjectileStyle style);
    int activeLanternStateCode() const;
    int groupLootDropCount() const;
    bool allEnemiesInsideWalkableRoom() const;
    float enemyVisualHeightM(int slot = 0) const;
    std::string enemyArchetypeName(int slot = 0) const;
    size_t activeCorpseEvaporations() const;
    size_t visibleCorpseCount() const;
    float enemyPsxFrame(int slot) const;
    float enemyTrueRadius(int slot = 0) const;
    static uint32_t generateRandomSeed(uint32_t avoid = 0);
    static float roomLightScaleFor(uint32_t seed, int roomIndex, bool outdoors = false);
    static float roomMistDensityFor(uint32_t seed, int roomIndex, bool outdoors = false);
    float roomLightScale() const;
    float roomMistDensity() const;
    size_t vistaPsxChestCount() const;
    bool classicChestsSkipped() const;
    int ammoStock(Ammo type) const;
    // Transient launch override; does not alter the saved graphics preference.
    const ControlsArt& modelArt() const;
    float soundGain() const;
    MenuAction takeMenuAction();
    std::vector<MenuAction> menuRows() const;
    void menuFeedback(std::string text);
    void finishRoomSetup();
    void startDungeon(uint32_t seed,float width,float depth,int chamber=0,
                      std::optional<LampKind> startingLamp=LampKind::WatchBeam,bool expanded=false);
    void startNavigation(uint32_t seed,float width,float depth,int chamber=0);
    void navigationFrame(float dt,hands::Pose head,const std::array<hands::Input,2>& inputs);
#ifndef __ANDROID__
    void previewSpecial(std::string_view name);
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
    struct VistaRelicBatch {
        int destination;
        std::string skin;
        const iron::WorldMesh* mesh;
        const std::vector<iron::Vec3>* normals;
    };
    std::vector<VistaRelicBatch> vistaRelicBatches() const;
    Json checkpoint() const;
    void restore(const Json& checkpoint);
    // The spatial interaction fixture observes the same placed targets used for drawing.
    bool backpackOpen() const;
    iron::Vec3 slotPosition(int slot) const;
    iron::Vec3 dollPosition(BodyPart part) const;
    iron::Vec3 dollHolsterPosition(int hand) const;
    iron::Vec3 ammoPocketPosition(Ammo type) const;
    iron::Vec3 grimoirePosition() const;
    bool grimoireOpen() const;
    float grimoireOpenProgress() const;
    bool usesPsxGrimoire() const;
    struct ParchmentDisciplineSummary {
        int rank = 0;
        int experience = 0;
        float progress = 0.f;
        size_t scribbleVerts = 0;
    };
    float parchmentUnfoldProgress() const;
    bool usesPsxParchmentMap() const;
    float parchmentNextFloorDistanceM() const;
    size_t parchmentMarginScribbleVerts() const;
    bool parchmentMarginScribblesWithinBounds() const;
    std::array<ParchmentDisciplineSummary, 4> parchmentDisciplineProgressSummary() const;
    iron::Vec3 lanternHookPosition() const;
    std::optional<iron::Vec3> lanternCupPosition() const;
    iron::Vec3 hipPosition(int hand) const;
    iron::Vec3 shoulderPosition(int hand) const;
    iron::Vec3 skinCondition() const;
    int targetHealth() const;
    int playerHealth() const;
    int playerMaxHealth() const;
    bool swarmBannerActive() const;
    std::string activeHintText() const;
    size_t activeFlashCount() const;
    bool doppelgangerActive() const;
    int residentInjury() const;
    std::optional<iron::Vec3> chestLatch() const;
    std::optional<iron::Vec3> renderedPsxChestLid() const;
    std::string serviceKindName() const;
    std::optional<iron::Vec3> serviceWorkPoint() const;
    std::optional<iron::Vec3> serviceToolPoint() const;
    int workroomCraftCount() const;
    bool itemReinforced(uint64_t id) const;
    std::vector<HostileProjectile> hostileProjectiles() const;
    bool residentPresent() const;
    iron::Vec3 residentCenter() const;
    int targetGuard() const;

    // Multistage Floor Boss & Multi-Surface MD3 Dismemberment inspection
    bool bossArenaActive() const;
    bool bossAlive() const;
    int bossFloor() const;
    std::string bossId() const;
    int bossStage() const;
    float bossHealth() const;
    float bossMaxHealth() const;
    bool bossCoreSealExposed() const;
    uint32_t bossSurfaceVisibilityMask() const;
    size_t bossLastRenderedTriangles() const;
    std::string bossCurrentMoveName() const;
    bool bossGateSealed(int floor = -1) const;
    float bossPostureDropM() const;
    std::optional<iron::Vec3> bossWorldFoot() const;
    std::optional<iron::Vec3> bossTagWorldPos(std::string_view tagName) const;
    bool bossCoreInDirectFov() const;

    // Destructible Arena Cover inspection
    enum class CoverState : uint8_t { Intact = 0, Damaged = 1, Shattered = 2 };
    size_t arenaCoverCount() const;
    CoverState arenaCoverState(size_t index) const;
    float arenaCoverHealth(size_t index) const;
    std::optional<iron::Vec3> arenaCoverPosition(size_t index) const;
    int arenaCoverBlockedProjectiles() const;
    int arenaCoverShatteredCount() const;
    size_t arenaCoverDebrisCount() const;
private:
    struct State;
    std::unique_ptr<State> state;
};
}

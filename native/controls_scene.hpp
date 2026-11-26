#pragma once
#include "avatar.hpp"
#include <memory>

namespace vesper::vr {
class ControlsScene {
public:
    explicit ControlsScene(const std::filesystem::path& root);
    ~ControlsScene();
    void frame(float dt,hands::Pose stageHead,const std::array<hands::Input,2>& inputs,bool menuDown);
    void trackingLost();
    iron::Vec3 offset() const;
    const std::array<iron::WorldMesh,5>& batches() const;
    Json checkpoint() const;
    void restore(const Json& checkpoint);
    // The spatial interaction fixture observes the same placed targets used for drawing.
    bool backpackOpen() const;
    iron::Vec3 slotPosition(int slot) const;
    iron::Vec3 dollPosition(BodyPart part) const;
    iron::Vec3 dollHolsterPosition(int hand) const;
    iron::Vec3 hipPosition(int hand) const;
    iron::Vec3 shoulderPosition(int hand) const;
    int targetHealth() const;
    int targetGuard() const;
private:
    struct State;
    std::unique_ptr<State> state;
};
}

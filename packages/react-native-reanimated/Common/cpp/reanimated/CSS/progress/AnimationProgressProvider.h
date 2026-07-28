#pragma once

#include <reanimated/CSS/configs/CSSAnimationConfig.h>
#include <reanimated/CSS/configs/CSSKeyframesConfig.h>
#include <reanimated/CSS/easing/EasingFunctions.h>
#include <reanimated/CSS/progress/KeyframeProgressProvider.h>
#include <reanimated/CSS/progress/RawProgressProvider.h>

#include <memory>

namespace reanimated::css {

enum class AnimationProgressState : std::uint8_t {
  Pending, // When the animation is waiting for the delay to pass
  Running,
  Paused,
  Finished
};

/// Everything about an animation's progress that an observer can react to.
struct AnimationProgress {
  AnimationProgressState state = AnimationProgressState::Pending;
  unsigned iteration = 1;
};

/// The boundaries crossed by the last progress change. Empty when the progress
/// only advanced within its current iteration, which is the common case.
///
/// `didIterate` is deliberately not a count. A single update can step over
/// several iterations at once, after a dropped frame or with a negative delay,
/// and browsers report that as one iteration boundary rather than one per
/// iteration stepped over.
struct AnimationProgressChanges {
  bool didStart{false};
  bool didIterate{false};
  bool didFinish{false};

  bool any() const {
    return didStart || didIterate || didFinish;
  }
};

class AnimationProgressProvider final : public KeyframeProgressProvider, public RawProgressProvider {
 public:
  AnimationProgressProvider(
      double timestamp,
      double duration,
      double delay,
      double iterationCount,
      AnimationDirection direction,
      EasingFunction easingFunction,
      const std::shared_ptr<KeyframeEasingConfigs> &keyframeEasingConfigs);

  void setIterationCount(double iterationCount);
  void setDirection(AnimationDirection direction);
  void setEasingFunction(const EasingFunction &easingFunction);

  AnimationDirection getDirection() const;
  double getGlobalProgress() const override;
  double getKeyframeProgress(double fromOffset, double toOffset) const override;

  AnimationProgressState getState() const;
  const AnimationProgressChanges &getChanges() const;
  double getStartTimestamp(double timestamp) const;

  double getDuration() const;
  double getDelay() const;
  double getIterationCount() const;
  unsigned getCurrentIteration() const;
  /// Time spent in the active phase, i.e. excluding the delay and any time the
  /// animation was paused. Zero while the animation is still delayed.
  double getActiveElapsedTime(double timestamp) const;

  void pause(double timestamp);
  void play(double timestamp);
  void update(double timestamp) override;
  void resetProgress() override;

 protected:
  std::optional<double> calculateRawProgress(double timestamp) override;

 private:
  double iterationCount_;
  AnimationDirection direction_;
  EasingFunction easingFunction_;
  std::shared_ptr<KeyframeEasingConfigs> keyframeEasingConfigs_;

  AnimationProgress progress_;
  // The progress the changes are measured against. It survives resetProgress
  // and never moves backwards, so replaying the progress after a settings
  // change reports neither a restart nor iterations already reported.
  AnimationProgress reportedProgress_;
  AnimationProgressChanges changes_;

  unsigned currentIteration_ = 1;
  double previousIterationsDuration_ = 0;
  double pauseTimestamp_ = 0;
  double totalPausedTime_ = 0;

  double getTotalPausedTime(double timestamp) const;
  bool shouldFinish(double timestamp) const;
  AnimationProgressState computeState(double timestamp) const;
  void setProgress(AnimationProgress progress);

  double updateIterationProgress(double currentIterationElapsedTime);
  double applyAnimationDirection(double iterationProgress) const;
};

} // namespace reanimated::css

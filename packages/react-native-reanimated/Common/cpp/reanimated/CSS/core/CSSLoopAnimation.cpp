#include <reanimated/CSS/core/CSSLoopAnimation.h>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

namespace reanimated::css {

CSSLoopAnimation::CSSLoopAnimation(
    const Tag viewTag,
    std::string animationName,
    const std::shared_ptr<AnimationStyleInterpolator> &interpolator,
    const std::shared_ptr<CSSAnimationSettings> &settings,
    const std::shared_ptr<KeyframeEasingConfigs> &keyframeEasingConfigs,
    CSSAnimation::Observer &observer,
    const double timestamp)
    : viewTag_(viewTag),
      animationName_(std::move(animationName)),
      settings_(settings),
      interpolator_(interpolator),
      progressProvider_(std::make_shared<AnimationProgressProvider>(
          timestamp,
          settings->duration,
          settings->delay,
          settings->iterationCount,
          settings->direction,
          getEasingFunctionFromConfig(settings->easingConfig),
          keyframeEasingConfigs)),
      observer_(observer) {
  if (settings->playState == AnimationPlayState::Paused) {
    progressProvider_->pause(timestamp);
  }
}

folly::dynamic CSSLoopAnimation::getCurrentInterpolationStyle(
    const std::shared_ptr<const ShadowNode> &shadowNode) const {
  return interpolator_->interpolate(shadowNode, progressProvider_, FALLBACK_INTERPOLATION_THRESHOLD);
}

bool CSSLoopAnimation::update(const double timestamp, OperationsLoop & /*loop*/) {
  progressProvider_->update(timestamp);
  reportProgressEvents();
  observer_.onAnimationUpdate(viewTag_);

  if (progressProvider_->getState() == AnimationProgressState::Finished && !settings_->hasForwardsFillMode()) {
    observer_.onAnimationNeedsRevert(viewTag_);
  }

  return progressProvider_->getState() == AnimationProgressState::Running;
}

void CSSLoopAnimation::setEventMask(const CSSEventMask eventMask) {
  eventMask_ = eventMask;
}

void CSSLoopAnimation::reportProgressEvents() {
  const auto &changes = progressProvider_->getChanges();
  if (eventMask_ == 0 || !changes.any()) {
    return;
  }

  if (changes.didStart && hasListener(eventMask_, CSSEventType::AnimationStart)) {
    reportStart();
  }
  if (changes.didIterate && hasListener(eventMask_, CSSEventType::AnimationIteration)) {
    reportIteration();
  }
  if (changes.didFinish && hasListener(eventMask_, CSSEventType::AnimationEnd)) {
    reportEnd();
  }
}

void CSSLoopAnimation::reportStart() {
  // A negative delay starts the animation partway through, capped at its total
  // active duration.
  const auto activeDuration = progressProvider_->getDuration() * progressProvider_->getIterationCount();
  const auto elapsedTime = std::clamp(-progressProvider_->getDelay(), 0.0, std::max(0.0, activeDuration));
  observer_.onAnimationEvent(viewTag_, animationName_, CSSEventType::AnimationStart, elapsedTime);
}

void CSSLoopAnimation::reportIteration() {
  // Reports the boundary the animation has most recently passed. An update that
  // steps over several iterations still reports one, which is what browsers do.
  const auto elapsedTime = (progressProvider_->getCurrentIteration() - 1) * progressProvider_->getDuration();
  observer_.onAnimationEvent(viewTag_, animationName_, CSSEventType::AnimationIteration, elapsedTime);
}

void CSSLoopAnimation::reportEnd() {
  const auto elapsedTime = progressProvider_->getDuration() * progressProvider_->getIterationCount();
  observer_.onAnimationEvent(viewTag_, animationName_, CSSEventType::AnimationEnd, elapsedTime);
}

void CSSLoopAnimation::reportCancellation(const double timestamp) {
  if (!hasListener(eventMask_, CSSEventType::AnimationCancel) ||
      progressProvider_->getState() == AnimationProgressState::Finished) {
    return;
  }
  observer_.onAnimationEvent(
      viewTag_, animationName_, CSSEventType::AnimationCancel, progressProvider_->getActiveElapsedTime(timestamp));
}

void CSSLoopAnimation::schedule(OperationsLoop &loop) {
  if (progressProvider_->getState() != AnimationProgressState::Paused) {
    const auto timestamp = loop.resolveTimestamp();
    loop.schedule(shared_from_this(), progressProvider_->getStartTimestamp(timestamp));
  }
}

void CSSLoopAnimation::unschedule(OperationsLoop &loop) {
  loop.remove(shared_from_this());
}

void CSSLoopAnimation::setAnimatedProperties(const std::unordered_set<std::string> &loopDrivenProperties) {
  interpolator_->setActiveProperties(loopDrivenProperties);
}

void CSSLoopAnimation::updateSettings(const PartialCSSAnimationSettings &updatedSettings, const double timestamp) {
  progressProvider_->resetProgress();

  if (updatedSettings.duration.has_value()) {
    settings_->duration = updatedSettings.duration.value();
    progressProvider_->setDuration(updatedSettings.duration.value());
  }
  if (updatedSettings.easingConfig.has_value()) {
    settings_->easingConfig = updatedSettings.easingConfig.value();
    progressProvider_->setEasingFunction(getEasingFunctionFromConfig(updatedSettings.easingConfig.value()));
  }
  if (updatedSettings.delay.has_value()) {
    settings_->delay = updatedSettings.delay.value();
    progressProvider_->setDelay(updatedSettings.delay.value());
  }
  if (updatedSettings.iterationCount.has_value()) {
    settings_->iterationCount = updatedSettings.iterationCount.value();
    progressProvider_->setIterationCount(updatedSettings.iterationCount.value());
  }
  if (updatedSettings.direction.has_value()) {
    settings_->direction = updatedSettings.direction.value();
    progressProvider_->setDirection(updatedSettings.direction.value());
  }
  if (updatedSettings.fillMode.has_value()) {
    settings_->fillMode = updatedSettings.fillMode.value();
  }
  if (updatedSettings.playState.has_value()) {
    settings_->playState = updatedSettings.playState.value();
    if (updatedSettings.playState.value() == AnimationPlayState::Paused) {
      progressProvider_->pause(timestamp);
    } else {
      progressProvider_->play(timestamp);
    }
  }

  progressProvider_->update(timestamp);
  // Reports only the boundaries the new settings genuinely crossed, since the
  // provider measures against what it last reported rather than against the
  // progress it just replayed.
  reportProgressEvents();
}

} // namespace reanimated::css

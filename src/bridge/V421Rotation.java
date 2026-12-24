package net.onestep.hybrid;

import java.util.HashMap;
import java.util.Map;
import java.util.concurrent.atomic.AtomicBoolean;

// Vape ModuleControlClaim and RotationControlClaim with OneStep catalog IDs.
final class V421Rotation {
    private final AtomicBoolean claimed;
    private final Map<Integer, Integer> priorities = new HashMap<>();
    private final AtomicBoolean pendingOwnerSet = new AtomicBoolean();
    protected Integer owner;
    protected Integer pendingOwner;
    private final boolean priorityAware;

    public V421Rotation(boolean priorityAware) {
        this.claimed = new AtomicBoolean();
        this.priorityAware = priorityAware;
    }

    public void setPriority(Integer module, int priority) {
        this.priorities.put(module, priority);
    }

    protected boolean isCurrentOwner(Integer module) {
        return this.owner != null && this.owner.equals(module);
    }

    public void setClaimed(boolean claimed) {
        this.claimed.set(claimed);
    }

    private void setPendingOwner(Integer module) {
        this.pendingOwnerSet.set(true);
        this.pendingOwner = module;
    }

    public boolean hasPendingOwner() {
        return this.pendingOwnerSet.get();
    }

    protected boolean release(Integer module) {
        if (this.priorityAware) {
            if (this.isPendingOwner(module)) {
                this.clearPendingOwner();
                return true;
            }
            if (!this.isCurrentOwner(module)) {
                return false;
            }
        }
        this.owner = null;
        this.claimed.set(false);
        return true;
    }

    public void clearPendingOwner() {
        this.pendingOwnerSet.set(false);
        this.pendingOwner = null;
    }

    protected boolean hasHigherPriorityThanCurrent(Integer module) {
        int requestedPriority = this.priorities.getOrDefault(module, 0);
        int currentPriority = this.priorities.getOrDefault(this.owner, 0);
        return requestedPriority > currentPriority;
    }

    protected boolean tryClaim(Integer module) {
        if (this.priorityAware) {
            if (this.claimed.get() || this.hasPendingOwner() && !this.isPendingOwner(module)) {
                return false;
            }
            this.clearPendingOwner();
        }
        this.owner = module;
        this.claimed.set(true);
        return true;
    }

    public boolean isClaimed() {
        return this.claimed.get();
    }

    protected boolean isPendingOwner(Integer module) {
        return this.pendingOwner != null && this.pendingOwner.equals(module);
    }

    public void clearClaimed() {
        this.claimed.set(false);
    }

    public void markClaimed() {
        this.claimed.set(true);
    }

    public boolean tryAcquire(Integer module) {
        if (this.tryClaim(module)) {
            return true;
        }
        if (this.priorityAware && this.isClaimed() && !this.isCurrentOwner(module)) {
            if (this.hasPendingOwner() && !this.isPendingOwner(module)) {
                return false;
            }
            if (!this.hasHigherPriorityThanCurrent(module)) {
                return false;
            }
            this.setPendingOwner(module);
        }
        return false;
    }
    public boolean isOwnedBy(Integer mod) {
        return this.isClaimed() && this.isCurrentOwner(mod) && !this.hasPendingOwner();
    }

    public boolean acquire(Integer mod) {
        return this.acquire(mod, false);
    }


    public boolean acquire(Integer mod, boolean allowPreemption) {
        if (allowPreemption && this.isClaimed() && !this.isCurrentOwner(mod) && adaptive) {
            if (this.hasHigherPriorityThanCurrent(mod) || relative) {
                Integer previousOwner = this.owner;
                this.clearPendingOwner();
                this.release(previousOwner);
            }
        }
        return this.tryAcquire(mod);
    }

    private boolean adaptive,relative,used,scaleAxes,tracking;
    boolean tracking(){return tracking;}
    private boolean clampStepToRemaining=true,angleBasedAcceleration,linearAcceleration,cubicAcceleration;
    private float tolerance,targetPitch,targetYaw,currentYaw,currentPitch,pendingPitchDelta,pendingYawDelta,speed,sensitivity;
    private static final float UNSET_ROTATION=-999f;
    private float getSpeed(){return speed;}
    private float getCurrentYaw(){return currentYaw;}
    private float getCurrentPitch(){return currentPitch;}
    private boolean isAxisScalingEnabled(){return scaleAxes;}
    private static float wrap(float angle){return (angle%360+540)%360-180;}

    private double controllerUpdateAccumulator;
    private int controllerUpdatesThisTick;
    private long controllerUpdateTimer;

    void beginTick(){
        used=false;
        controllerUpdateTimer=System.nanoTime();
        if (!tracking) return;
        double targetUpdates = Math.round(50.0f * this.getSensitivityTimeScale());
        double remainingUpdates = Math.max(targetUpdates - (double)this.controllerUpdatesThisTick, 0.0);
        this.advanceControllerUpdates(remainingUpdates);
        this.controllerUpdatesThisTick = 0;
    }

    void beforeRender(double timerSpeed) {
        if (!tracking) return;
        long time=System.nanoTime();
        double elapsedGameMillis=(time-controllerUpdateTimer)/1000000.0*timerSpeed;
        controllerUpdateTimer=time;
        advanceControllerUpdates(elapsedGameMillis * (double)this.getSensitivityTimeScale());
    }

    private void resetSchedule() {
        tracking=false;
        controllerUpdateAccumulator=0;
        controllerUpdatesThisTick=0;
        controllerUpdateTimer=System.nanoTime();
    }
    void endTick(){if (!used && owner!=null) drop(owner);}
    void drop(int id){
        if (isPendingOwner(id)) clearPendingOwner();
        if (isCurrentOwner(id)) {
            release(id);
            resetSchedule();
            pendingYawDelta=pendingPitchDelta=0;
        }
    }
    boolean take(int id,boolean preempt,boolean relativeMode) {
        if (isOwnedBy(id)) {used=true;return true;}
        if (!acquire(id,preempt)) return false;
        resetSchedule();
        scaleAxes=relativeMode;
        angleBasedAcceleration=linearAcceleration=cubicAcceleration=false;
        relative=relativeMode;
        adaptive=true;
        used=true;
        pendingYawDelta=pendingPitchDelta=0;
        return true;
    }

    void acceleration(boolean angle,boolean linear,boolean cubic,boolean scale) {
        angleBasedAcceleration=angle;
        linearAcceleration=linear;
        cubicAcceleration=cubic;
        scaleAxes=scale;
    }
    public float getSensitivityTimeScale() {
        float sensitivityBase = sensitivity * 0.6f + 0.2f;
        float currentScale = sensitivityBase * sensitivityBase * sensitivityBase * 8.0f;
        float referenceBase = 0.5f;
        float referenceScale = referenceBase * referenceBase * referenceBase * 8.0f;
        return referenceScale / currentScale;
    }

    void steer(float yaw,float pitch,float goalYaw,float goalPitch,float speed,float sensitivity){
        tracking=true;
        currentYaw=yaw;
        currentPitch=pitch;
        targetYaw=goalYaw;
        targetPitch=goalPitch;
        this.speed=speed;
        this.sensitivity=sensitivity;
    }

    void advanceControllerUpdates(double updateCount) {
        this.controllerUpdateAccumulator += updateCount;
        int wholeUpdates = (int)Math.round(this.controllerUpdateAccumulator);
        float unit=getMouseScale()*.15f;
        for (int updateIndex = 0; updateIndex < wholeUpdates; ++updateIndex) {
            boolean doneYaw=updateYaw(),donePitch=updatePitch();
            int yawSteps=(int)pendingYawDelta, pitchSteps=(int)pendingPitchDelta;
            currentYaw+=yawSteps*unit;
            currentPitch=Math.clamp(currentPitch+pitchSteps*unit,-90,90);
            pendingYawDelta-=yawSteps;
            pendingPitchDelta-=pitchSteps;
            // Completed controllers consume their time budget even if the remaining steps are idle.
            if (doneYaw && donePitch && yawSteps==0 && pitchSteps==0) break;
        }
        controllerUpdatesThisTick+=wholeUpdates;
        this.controllerUpdateAccumulator -= (double)wholeUpdates;
    }
    float yaw(){return currentYaw;}
    float pitch(){return currentPitch;}

    protected float getMouseScale() {
        float sensitivityBase = sensitivity * 0.6f + 0.2f;
        return sensitivityBase * sensitivityBase * sensitivityBase * 8.0f;
    }

    protected boolean isOutsideTolerance(double absoluteError) {
        float rotationPerStep = this.getMouseScale() * 0.15f;
        return Math.round(absoluteError / rotationPerStep) > Math.max(Math.round(this.tolerance / rotationPerStep), 0L);
    }

    protected double applyYawAcceleration(double step, double absoluteError) {
        if (this.angleBasedAcceleration) {
            return step * (225.0 + absoluteError) / 180.0;
        }
        if (this.linearAcceleration) {
            return step + absoluteError * 0.05;
        }
        if (!this.cubicAcceleration) {
            return step;
        }
        double normalizedError = absoluteError / 100.0;
        double shiftedError = normalizedError + 0.7;
        double multiplier = 0.4 + 2.0 * Math.pow(shiftedError, 3.0) + Math.pow(shiftedError, 2.0);
        return step * Math.min(Math.max(1.0, multiplier), 4.0);
    }

    protected double applyPitchAcceleration(double step, double absoluteError) {
        if (this.angleBasedAcceleration) {
            return step * (135.0 + absoluteError) / 90.0;
        }
        if (this.linearAcceleration) {
            return step + absoluteError * 0.05;
        }
        if (!this.cubicAcceleration) {
            return step;
        }
        double normalizedError = absoluteError / 75.0;
        double shiftedError = normalizedError + 0.7;
        double multiplier = 0.4 + 2.0 * Math.pow(shiftedError, 3.0) + Math.pow(shiftedError, 2.0);
        return step * Math.max(1.0, multiplier);
    }

    protected float addPendingStep(float pendingDelta, double error, double step) {
        if (!this.clampStepToRemaining) {
            return (float)(error > 0.0 ? pendingDelta + step : pendingDelta - step);
        }
        double remainingSteps = Math.abs(error / (this.getMouseScale() * 0.15f));
        double appliedStep = Math.min(step, remainingSteps);
        return (float)(error > 0.0 ? pendingDelta + appliedStep : pendingDelta - appliedStep);
    }

    public boolean updatePitch() {
        if (this.targetPitch == UNSET_ROTATION) {
            return true;
        }
        float currentPitch = this.getCurrentPitch() == -90.0f ? -89.99f : this.getCurrentPitch();
        float mouseScale = this.getMouseScale();
        float predictedYaw = this.getCurrentYaw() + (float)(int)this.pendingYawDelta * mouseScale * 0.15f;
        float predictedPitch = currentPitch - (float)(int)(-this.pendingPitchDelta) * mouseScale * 0.15f;
        double yawError = wrap((this.targetYaw - predictedYaw) % 360.0f);
        double pitchError = wrap((this.targetPitch - predictedPitch) % 360.0f);
        double absolutePitchError = Math.abs(pitchError);
        if (!this.isOutsideTolerance(absolutePitchError)) {
            return true;
        }
        double step = this.getSpeed() * 0.25;
        double axisRatio = absolutePitchError / Math.abs(yawError);
        if (this.isAxisScalingEnabled() && axisRatio < 1.0) {
            step *= axisRatio;
        }
        step = this.applyPitchAcceleration(step, absolutePitchError);
        this.pendingPitchDelta = this.addPendingStep(this.pendingPitchDelta, pitchError, step);
        return false;
    }

    public boolean updateYaw() {
        if (this.targetYaw == UNSET_ROTATION) {
            return true;
        }
        float mouseScale = this.getMouseScale();
        float predictedYaw = this.getCurrentYaw() + (float)(int)this.pendingYawDelta * mouseScale * 0.15f;
        float predictedPitch = this.getCurrentPitch() - (float)(int)(-this.pendingPitchDelta) * mouseScale * 0.15f;
        double yawError = wrap((this.targetYaw - predictedYaw) % 360.0f);
        double pitchError = wrap((this.targetPitch - predictedPitch) % 360.0f);
        double absoluteYawError = Math.abs(yawError);
        if (!this.isOutsideTolerance(absoluteYawError)) {
            return true;
        }
        double step = this.getSpeed() * 0.25;
        double axisRatio = absoluteYawError / Math.abs(pitchError);
        if (this.isAxisScalingEnabled() && axisRatio < 1.0) {
            step *= axisRatio;
        }
        step = this.applyYawAcceleration(step, absoluteYawError);
        this.pendingYawDelta = this.addPendingStep(this.pendingYawDelta, yawError, step);
        return false;
    }

}

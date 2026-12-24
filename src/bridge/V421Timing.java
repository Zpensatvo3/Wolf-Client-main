package net.onestep.hybrid;

import java.util.Random;

// Vape 4.21 ClickEngine timing. The input adapter supplies the two endpoints and mode.
final class V421Timing {
    private final Random random = new Random();
    private final AutoClickerTimingState timingState = new AutoClickerTimingState(random.nextLong());
    private boolean burstActive, fastPhaseActive = true;
    private int slowPhaseLength, fastPhaseClickCount, slowPhaseClickCount, configuredFastPhaseLength;
    private int burstClickCount, burstLength;
    private long lastClickDelayMillis;

    long next(int a, int b, int randomizationModeIndex) {
        int minimumCps = Math.max(1, Math.min(a, b));
        int maximumCps = Math.max(minimumCps, Math.max(a, b));
        int cpsRangeSize = maximumCps - minimumCps;
        int selectedCps = cpsRangeSize <= 0
                ? minimumCps
                : this.random.nextInt(cpsRangeSize) + minimumCps + 1;

        if (randomizationModeIndex == 0) {
            this.lastClickDelayMillis = 1000 / selectedCps;
            return this.lastClickDelayMillis;
        }
        if (selectedCps == 0) {
            selectedCps = 1;
        }
        if (randomizationModeIndex == 1) {
            return this.calculateLegacyRandomizedDelay(selectedCps);
        }

        this.timingState.configureCpsRange(minimumCps, maximumCps);
        return this.timingState.getNextDelayMillis();
    }

    private long calculateLegacyRandomizedDelay(int selectedCps) {
        if (!this.burstActive) {
            this.lastClickDelayMillis = 1000 / selectedCps;
            if (this.random.nextInt(4) == 1) {
                this.burstActive = true;
                this.burstLength = 1 + this.random.nextInt(5);
            } else if (this.random.nextInt(10) != 1 && this.random.nextInt(10) == 1) {
                this.burstActive = true;
                this.burstLength = 5 + this.random.nextInt(10);
            }
        }
        if (this.burstActive && ++this.burstClickCount >= this.burstLength) {
            this.burstClickCount = 0;
            this.burstActive = false;
        }
        if (this.random.nextInt(48) % (this.fastPhaseActive ? 6 : 10) == 0 && !this.burstActive) {
            this.lastClickDelayMillis += this.random.nextInt(45) + 40L;
        }
        if (this.fastPhaseActive) {
            if (++this.fastPhaseClickCount >= this.configuredFastPhaseLength) {
                this.slowPhaseLength = 75 + this.random.nextInt(125);
                this.fastPhaseActive = false;
                this.fastPhaseClickCount = 0;
            }
            long phaseDelay = this.random.nextInt(5) == 3 ? 50L : 25L;
            return this.lastClickDelayMillis + phaseDelay;
        }
        if (++this.slowPhaseClickCount >= this.slowPhaseLength) {
            this.fastPhaseActive = true;
            this.configuredFastPhaseLength = 7 + this.random.nextInt(8);
            this.slowPhaseClickCount = 0;
        }
        return this.lastClickDelayMillis;
    }

}

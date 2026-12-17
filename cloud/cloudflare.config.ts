import { bindings, defineConfig } from "cf/config";
import * as entrypoint from "./worker.mjs" with { type: "cf-worker" };

export default defineConfig({
  worker: {
    name: "onestep-sync",
    entrypoint,
    compatibilityDate: "2026-12-17",
    workersDev: true,
    observability: { enabled: true, logs: { enabled: true, headSamplingRate: 0.05 },
      traces: { enabled: true, headSamplingRate: 0.01 } },
    env: {
      DB: bindings.d1({ id: "d5c82974-463a-4ad8-b4d3-31a7a2efdd23", name: "onestep-sync" }),
      LIMIT: bindings.rateLimit({ namespace: "17461518", simple: { limit: 60, period: 60 } }),
      CREATE: bindings.rateLimit({ namespace: "17461519", simple: { limit: 6, period: 60 } })
    }
  }
});

import { userInfo } from "node:os";
import { describe, expect, it } from "vitest";
import { isDisposableWindowsRunner } from "./disposable-runner.js";
import type { MachineFacts } from "./disposable-runner.js";

const RUNNER: MachineFacts = {
  platform: "win32",
  environment: { GITHUB_ACTIONS: "true", RUNNER_ENVIRONMENT: "github-hosted", RUNNER_OS: "Windows", RUNNER_TEMP: "D:\\a\\_temp" },
  user: "runneradmin",
};
const IS_WINDOWS_JOB = process.platform === "win32" && process.env.GITHUB_ACTIONS === "true";

describe("the gate before the user's own PATH and credentials", () => {
  it("opens on a Windows runner of GitHub", () => {
    expect(isDisposableWindowsRunner(RUNNER)).toBe(true);
  });

  it.each(Object.keys(RUNNER.environment))("stays shut without %s", (name) => {
    expect(isDisposableWindowsRunner({ ...RUNNER, environment: { ...RUNNER.environment, [name]: undefined } })).toBe(false);
  });

  it("stays shut on a runner someone owns, for another account and on another system", () => {
    expect(isDisposableWindowsRunner({ ...RUNNER, environment: { ...RUNNER.environment, RUNNER_ENVIRONMENT: "self-hosted" } })).toBe(false);
    expect(isDisposableWindowsRunner({ ...RUNNER, user: "someone" })).toBe(false);
    expect(isDisposableWindowsRunner({ ...RUNNER, platform: "linux" })).toBe(false);
  });

  it.runIf(IS_WINDOWS_JOB)("is open in this job, so that what it guards is not left out unseen", () => {
    expect(isDisposableWindowsRunner({ platform: process.platform, environment: process.env, user: userInfo().username })).toBe(true);
  });
});

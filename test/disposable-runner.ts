/** The machine a test runs on, as far as it tells one GitHub made for this job alone from a machine someone owns. */
export interface MachineFacts {
  platform: NodeJS.Platform;
  environment: Readonly<Record<string, string | undefined>>;
  user: string;
}

const RUNNER_USER = "runneradmin";

/**
 * Whether the machine is a Windows runner GitHub made for this one job and throws away after it, the only place where a
 * test may write the user's PATH and the user's credentials.
 *
 * @implNote The account's name stands beside the variables, since a shell can be left with variables but not with it.
 */
export function isDisposableWindowsRunner({ platform, environment, user }: MachineFacts): boolean {
  const isHosted = environment.GITHUB_ACTIONS === "true" && environment.RUNNER_ENVIRONMENT === "github-hosted" && environment.RUNNER_OS === "Windows";
  return platform === "win32" && isHosted && (environment.RUNNER_TEMP ?? "") !== "" && user === RUNNER_USER;
}

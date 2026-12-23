import { defineConfig } from "vitest/config";

// Only this repo's own tests, never a dependency's, which run in their own repos, and one file after another, since on a
// runner of GitHub one writes the user's PATH while another checks that nothing did.
export default defineConfig({
  test: { include: ["src/**/*.test.ts", "test/**/*.test.ts"], exclude: ["siblings/**", "node_modules/**"], fileParallelism: false },
});

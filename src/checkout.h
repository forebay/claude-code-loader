#ifndef CHECKOUT_H
#define CHECKOUT_H

/**
 * The folder Claude Code files a project under when it is started in folder, freed by the caller: the root of the git
 * checkout around it, for a worktree that of its main checkout, and folder itself outside of git. NULL when memory runs
 * out.
 */
char *claude_project_folder(const char *folder);

#endif

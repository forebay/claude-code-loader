#ifndef CHECKOUT_H
#define CHECKOUT_H

/** The root of the git checkout folder is in, freed; NULL when it is in none, or with *is_out_of_memory set to 1. */
char *checkout_root(const char *folder, int *is_out_of_memory);

/** The branch the checkout at root is on, freed; NULL when it is on none, or as checkout_root. */
char *checkout_branch(const char *root, int *is_out_of_memory);

/**
 * The checkout that keeps what Claude Code files once for all worktrees of the one at root, freed: the main checkout, or
 * root itself when it is no worktree or git keeps it for another place. NULL when a worktree has no main checkout, or as checkout_root.
 */
char *keeping_checkout(const char *root, int *is_out_of_memory);

/**
 * The folder Claude Code files a project under when it is started in folder, a real_folder, freed by the caller:
 * keeping_checkout of the checkout around it, the repository's own folder for a worktree without one, and folder itself
 * outside of git. NULL when memory runs out.
 */
char *claude_project_folder(const char *folder);

#endif

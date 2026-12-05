#define _POSIX_C_SOURCE 200809L
#include "app/data_paths.h"
#include "editor/scene_editor_document.h"
#include "scene_editor_particle_recording.h"
#include <errno.h>
#include <limits.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;

bool SceneEditorParticleImport(const char *index, char *scene, size_t capacity,
                               char *message, size_t size) {
  char helper[PATH_MAX], root[PATH_MAX], parent[PATH_MAX],
      response[PATH_MAX + 512];
  const char *bundled = getenv("RAY_TRACING_PARTICLE_HELPER");
  if (bundled)
    snprintf(helper, sizeof(helper), "%s", bundled);
  else if (!ray_tracing_find_program_root(root, sizeof(root)) ||
           snprintf(helper, sizeof(helper), "%s/tools/particle_recording.py",
                    root) >= (int)sizeof(helper)) {
    snprintf(message, size, "Cannot locate ParticleSim importer.");
    return false;
  }
  snprintf(parent, sizeof(parent), "%s", SceneEditorDocumentPath());
  char *slash = strrchr(parent, '/');
  if (!slash || !index || index[0] != '/') {
    snprintf(message, size, "Choose an absolute replay.json path.");
    return false;
  }
  *slash = 0;
  int fds[2];
  pid_t pid;
  if (pipe(fds) != 0)
    return false;
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_adddup2(&actions, fds[1], STDOUT_FILENO);
  posix_spawn_file_actions_adddup2(&actions, fds[1], STDERR_FILENO);
  posix_spawn_file_actions_addclose(&actions, fds[0]);
  posix_spawn_file_actions_addclose(&actions, fds[1]);
  char *args[] = {"python3",  "-B",   helper, (char *)index,
                  "--parent", parent, NULL};
  int error = posix_spawnp(&pid, "python3", &actions, NULL, args, environ);
  posix_spawn_file_actions_destroy(&actions);
  close(fds[1]);
  if (error) {
    close(fds[0]);
    snprintf(message, size, "Cannot start importer: %s", strerror(error));
    return false;
  }
  size_t used = 0;
  char chunk[512];
  ssize_t n;
  while ((n = read(fds[0], chunk, sizeof(chunk))) > 0 ||
         (n < 0 && errno == EINTR)) {
    if (n <= 0)
      continue;
    size_t count = (size_t)n;
    if (count >= sizeof(response) - used)
      count = sizeof(response) - used - 1;
    memcpy(response + used, chunk, count);
    used += count;
  }
  close(fds[0]);
  response[used] = 0;
  response[strcspn(response, "\r\n")] = 0;
  int status;
  while (waitpid(pid, &status, 0) < 0)
    if (errno != EINTR)
      return false;
  if (!WIFEXITED(status) || WEXITSTATUS(status) || response[0] != '/' ||
      strlen(response) >= capacity) {
    snprintf(message, size, "Particle import failed: %.420s", response);
    return false;
  }
  strcpy(scene, response);
  return true;
}

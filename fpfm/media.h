#ifndef MEDIA_H
#define MEDIA_H
/* kinds: 0 = not media, 1 = image, 2 = video, 3 = audio */
int media_kind(const char *name);
/* returns 0 = closed, 1 = next image, -1 = previous image, -2 = error (see media_error) */
int media_image(const char *path, const char *name);
/* returns 0 = ok/closed, -2 = error (see media_error) */
int media_video(const char *path, const char *name);
/* audio: information screen (no sound output yet). returns 0 closed, 1 next, -1 previous, -2 error */
int media_audio(const char *path, const char *name);
const char *media_error(void);
/* video: 1 = drop late frames to stay in sync, 0 = show every frame (slow motion when the phone is too slow) */
extern int media_frameskip;
#endif

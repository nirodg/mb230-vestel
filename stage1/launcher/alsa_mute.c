/* stage1/launcher/alsa_mute.c — list + mute the TV's audio controls (ALSA).
 * The stock aurora plays live-TV audio through the NVT DSP (card 0
 * "tdp_scard_audio"). This tool lists that card's mixer elements and, with
 * --mute, drives every volume control to 0 / mutes every switch so the stock
 * channel audio stops bleeding through behind OpenTV.
 *
 * Build (dynamic — needs libasound on the TV):
 *   docker run --rm --network host -v "$PWD":/w -w /w ubuntu:16.04 sh -c \
 *     'apt-get update -qq && apt-get install -y -qq gcc-arm-linux-gnueabihf && \
 *      arm-linux-gnueabihf-gcc -O2 -marm -mfloat-abi=hard \
 *      alsa_mute.c -o alsa_mute -lasound -L/vendor/lib && \
 *      arm-linux-gnueabihf-strip alsa_mute'
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <alsa/asoundlib.h>

static int do_mute = 0;

static void handle_elem(snd_mixer_elem_t *e)
{
    const char *name = snd_mixer_selem_get_name(e);
    int is_switch = snd_mixer_selem_has_playback_switch(e) ||
                    snd_mixer_selem_has_capture_switch(e);
    int is_vol = snd_mixer_selem_has_playback_volume(e) ||
                 snd_mixer_selem_has_capture_volume(e);
    if (!is_switch && !is_vol) return;

    long vmin = 0, vmax = 0;
    if (is_vol) {
        snd_mixer_selem_get_playback_volume_range(e, &vmin, &vmax);
        long v;
        snd_mixer_selem_get_playback_volume(e, SND_MIXER_SCHN_FRONT_LEFT, &v);
        printf("%-24s vol %ld..%ld cur=%ld\n", name, vmin, vmax, v);
        if (do_mute)
            snd_mixer_selem_set_playback_volume_all(e, vmin);
    }
    if (is_switch) {
        int sw;
        snd_mixer_selem_get_playback_switch(e, SND_MIXER_SCHN_FRONT_LEFT, &sw);
        printf("%-24s switch cur=%d\n", name, sw);
        if (do_mute)
            snd_mixer_selem_set_playback_switch_all(e, 0);
    }
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--mute")) do_mute = 1;

    int rc;
    snd_mixer_t *m;
    if ((rc = snd_mixer_open(&m, 0)) < 0) {
        printf("mixer open hw:0 failed: %s\n", snd_strerror(rc));
        return 1;
    }
    if ((rc = snd_mixer_attach(m, "hw:0")) < 0) {
        printf("attach hw:0 failed: %s\n", snd_strerror(rc));
        return 1;
    }
    snd_mixer_selem_register(m, NULL, NULL);
    snd_mixer_load(m);

    printf("=== hw:0 (tdp_scard_audio) controls%s ===\n", do_mute ? " [MUTING]" : "");
    snd_mixer_elem_t *e;
    for (e = snd_mixer_first_elem(m); e; e = snd_mixer_elem_next(e))
        handle_elem(e);
    printf("=== done%s ===\n", do_mute ? " (muted)" : "");
    snd_mixer_close(m);
    return 0;
}

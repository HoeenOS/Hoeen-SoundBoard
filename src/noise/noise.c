/* The noise suppression of the microphone: a LADSPA plugin around RNNoise (a small neural network that knows voices),
 * loaded by PipeWire's filter chain (data/clean-microphone.conf).
 * SPDX-License-Identifier: GPL-3.0-only */

#include <ladspa.h>
#include <rnnoise.h>
#include <stdlib.h>
#include <string.h>

#define RATE 48000 /* what RNNoise was trained with; the filter chain asks for it */
#define FRAME 480  /* it takes 10 ms at once */
#define HOLD 25    /* frames the gate stays open after the last voice: the end of a word, a short breath */
#define VOICE 0.5f /* how sure it has to be that somebody speaks */
#define REST 0.03f /* what is left of the rest between the words: -30 dB */

typedef struct
{
    DenoiseState *state;
    const LADSPA_Data *left, *right;
    LADSPA_Data *out;
    float input[2][FRAME], output[FRAME];
    unsigned long at; /* how much of the frame is filled; the output is one frame behind */
    int hold;
    float gain;
} Noise;

static LADSPA_Handle instantiate(const LADSPA_Descriptor *descriptor, unsigned long rate)
{
    Noise *n;
    (void)descriptor;
    if (rate != RATE || rnnoise_get_frame_size() != FRAME || !(n = calloc(1, sizeof(*n))))
        return NULL;
    if (!(n->state = rnnoise_create(NULL)))
    {
        free(n);
        return NULL;
    }
    return n;
}

static void connect_port(LADSPA_Handle handle, unsigned long port, LADSPA_Data *data)
{
    Noise *n = handle;
    if (port == 0)
        n->left = data;
    else if (port == 1)
        n->right = data;
    else
        n->out = data;
}

static void activate(LADSPA_Handle handle)
{
    Noise *n = handle;
    rnnoise_init(n->state, NULL);
    memset(n->input, 0, sizeof(n->input));
    memset(n->output, 0, sizeof(n->output));
    n->at = 0;
    n->hold = 0;
    n->gain = REST;
}

static void frame(Noise *n)
{
    float voice, to, step;
    int i, side, live[2] = {0, 0};
    float half, *in = n->input[0];

    /* Both sides become one voice. A side without any signal doesn't count (a microphone with one channel, a headset
     * wired on one side): the voice would be half as loud */
    for (side = 0; side < 2; side++)
        for (i = 0; i < FRAME && !live[side]; i++)
            live[side] = n->input[side][i] != 0.0f;
    half = live[0] && live[1] ? 0.5f : 1.0f;
    for (i = 0; i < FRAME; i++)
        in[i] = (in[i] + n->input[1][i]) * half;
    voice = rnnoise_process_frame(n->state, n->output, in);

    /* What it leaves of a keyboard while nobody speaks is turned down too. Opens within 10 ms, closes slowly */
    n->hold = voice >= VOICE ? HOLD : n->hold > 0 ? n->hold - 1 : 0;
    to = n->hold ? 1.0f : REST;
    step = (to - n->gain) / (to > n->gain ? FRAME : FRAME * 8);
    for (i = 0; i < FRAME; i++)
    {
        n->gain += step;
        n->output[i] *= n->gain;
    }
}

static void run(LADSPA_Handle handle, unsigned long count)
{
    Noise *n = handle;
    unsigned long i;
    if (!n->left || !n->right || !n->out)
        return;
    for (i = 0; i < count; i++)
    {
        /* it wants the range of 16 bit samples; read before writing: the ports may share a buffer */
        n->input[0][n->at] = n->left[i] * 32768.0f;
        n->input[1][n->at] = n->right[i] * 32768.0f;
        n->out[i] = n->output[n->at] / 32768.0f;
        if (++n->at == FRAME)
        {
            n->at = 0;
            frame(n);
        }
    }
}

static void cleanup(LADSPA_Handle handle)
{
    Noise *n = handle;
    rnnoise_destroy(n->state);
    free(n);
}

static const LADSPA_PortDescriptor ports[] = {LADSPA_PORT_INPUT | LADSPA_PORT_AUDIO,
                                              LADSPA_PORT_INPUT | LADSPA_PORT_AUDIO,
                                              LADSPA_PORT_OUTPUT | LADSPA_PORT_AUDIO};
static const char *const names[] = {"Left", "Right", "Out"};
static const LADSPA_PortRangeHint hints[3];

static const LADSPA_Descriptor descriptor = {
    .UniqueID = 0,
    .Label = "noise",
    .Properties = LADSPA_PROPERTY_HARD_RT_CAPABLE,
    .Name = "Hoeen Noise Suppression",
    .Maker = "Hoeen",
    .Copyright = "GPL-3.0-only",
    .PortCount = 3,
    .PortDescriptors = ports,
    .PortNames = names,
    .PortRangeHints = hints,
    .instantiate = instantiate,
    .connect_port = connect_port,
    .activate = activate,
    .run = run,
    .cleanup = cleanup,
};

const LADSPA_Descriptor *ladspa_descriptor(unsigned long index)
{
    return index == 0 ? &descriptor : NULL;
}

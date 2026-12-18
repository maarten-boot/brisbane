/*
 * Brisbane P4.6, T-V30: a MIDI keyboard stand-in. Creates an ALSA sequencer client
 * "Brisbane MIDI test" with one readable port (what a USB keyboard looks like to an
 * app), waits, plays notes to whoever subscribed, waits, exits (the port goes away).
 * usage: midisrc <seconds before> <notes> [seconds after] [name]
 * build: cc -O2 -o midisrc midisrc.c -lasound
 * Part of Brisbane (GPLv3); see ../../CREDITS.
 */
#include <alsa/asoundlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static void send(snd_seq_t *seq, int port, int on, int note)
{
	snd_seq_event_t ev;

	snd_seq_ev_clear(&ev);
	snd_seq_ev_set_source(&ev, port);
	snd_seq_ev_set_subs(&ev);
	snd_seq_ev_set_direct(&ev);
	if (on)
	{
		snd_seq_ev_set_noteon(&ev, 0, note, 100);
	}
	else
	{
		snd_seq_ev_set_noteoff(&ev, 0, note, 0);
	}
	snd_seq_event_output_direct(seq, &ev);
}

int main(int argc, char **argv)
{
	snd_seq_t *seq;
	int before = argc > 1 ? atoi(argv[1]) : 2;
	int notes = argc > 2 ? atoi(argv[2]) : 4;
	int after = argc > 3 ? atoi(argv[3]) : 1;

	if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_OUTPUT, 0) < 0)
	{
		fprintf(stderr, "midisrc: no ALSA sequencer\n");
		return 1;
	}
	const char *name = argc > 4 ? argv[4] : "Brisbane MIDI test";
	snd_seq_set_client_name(seq, name);
	int port = snd_seq_create_simple_port(seq, name, SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ,
		SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
	if (port < 0)
	{
		fprintf(stderr, "midisrc: cannot create port\n");
		return 1;
	}
	fprintf(stderr, "midisrc: %d:%d up, notes in %d s\n", snd_seq_client_id(seq), port, before);
	sleep(before);
	for (int i = 0; i < notes; i++)
	{
		int note = 48 + (i * 7) % 24;
		send(seq, port, 1, note);
		usleep(400000);
		send(seq, port, 0, note);
		usleep(100000);
	}
	fprintf(stderr, "midisrc: %d notes sent\n", notes);
	sleep(after);
	snd_seq_close(seq);
	return 0;
}

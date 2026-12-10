// SPDX-License-Identifier: GPL-3.0-or-later
#include "audio/audio.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glib/gstdio.h>

namespace {

// For automated tests only: LCOS_NOTES_AUDIO_TEST=1 uses a generated tone instead of a microphone
// and discards playback instead of opening the sound card.
bool test_mode() { return std::getenv("LCOS_NOTES_AUDIO_TEST") != nullptr; }

// Largest peak across channels, 0..1, or -1 if the message is not a level message.
double level_of(GstMessage *m) {
    const GstStructure *s = gst_message_get_structure(m);
    if (!s || !gst_structure_has_name(s, "level")) return -1;
    const GValue *v = gst_structure_get_value(s, "peak");
    if (!v) return -1;
    double db = -100;
    if (GST_VALUE_HOLDS_ARRAY(v)) {
        for (guint i = 0; i < gst_value_array_get_size(v); ++i)
            db = std::max(db, g_value_get_double(gst_value_array_get_value(v, i)));
    } else if (G_VALUE_HOLDS_BOXED(v)) {
        auto *a = static_cast<GValueArray *>(g_value_get_boxed(v));
        for (guint i = 0; a && i < a->n_values; ++i) db = std::max(db, g_value_get_double(g_value_array_get_nth(a, i)));
    } else {
        return -1;
    }
    return std::min(1.0, std::pow(10.0, db / 20.0));
}

std::string friendly(const std::string &detail) {
    return "Recording failed. Check that a microphone is plugged in and that the sound service is running.\n(" +
           detail + ")";
}

}  // namespace

// ---------------------------------------------------------------- Recorder

Recorder::~Recorder() {
    force_.disconnect();
    teardown();
}

void Recorder::teardown() {
    if (watch_) g_source_remove(watch_);
    watch_ = 0;
    if (pipe_) {
        gst_element_set_state(pipe_, GST_STATE_NULL);   // releases the microphone
        gst_object_unref(pipe_);
    }
    pipe_ = nullptr;
    paused_ = false;
}

bool Recorder::start(const std::string &final_path) {
    if (pipe_) return false;
    final_ = final_path;
    part_ = final_path + ".part";
    std::string source = test_mode() ? "audiotestsrc is-live=true wave=sine freq=330 volume=0.4" : "pulsesrc";
    const bool wav = final_.size() > 4 && final_.compare(final_.size() - 4, 4, ".wav") == 0;
    if (wav && !gst_element_factory_find("wavenc")) {
        signal_error.emit("WAV recording is not available on this system (the GStreamer wavenc part is missing).\n"
                          "Choose Ogg Vorbis in All notes > Voice recordings format.");
        return false;
    }
    // WAV: voice quality, 16 bit mono 44.1 kHz (about 5 MB per minute). Ogg Vorbis is far smaller.
    std::string desc = wav ? source + " ! audioconvert ! audioresample ! audio/x-raw,format=S16LE,channels=1,rate=44100"
                                      " ! level interval=50000000 post-messages=true ! wavenc ! filesink name=out"
                           : source + " ! audioconvert ! audioresample ! level interval=50000000 post-messages=true"
                                      " ! vorbisenc quality=0.4 ! oggmux ! filesink name=out";
    GError *err = nullptr;
    pipe_ = gst_parse_launch(desc.c_str(), &err);
    if (!pipe_ || err) {
        std::string why = err ? err->message : "pipeline";
        g_clear_error(&err);
        teardown();
        signal_error.emit(friendly(why));
        return false;
    }
    if (GstElement *out = gst_bin_get_by_name(GST_BIN(pipe_), "out")) {
        g_object_set(out, "location", part_.c_str(), nullptr);
        gst_object_unref(out);
    }
    GstBus *bus = gst_element_get_bus(pipe_);
    watch_ = gst_bus_add_watch(bus, &Recorder::on_bus, this);
    gst_object_unref(bus);
    banked_ms_ = 0;
    clock_start();
    if (gst_element_set_state(pipe_, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        teardown();
        g_unlink(part_.c_str());
        signal_error.emit(friendly("could not start the audio device"));
        return false;
    }
    return true;
}

void Recorder::toggle_pause() {
    if (!pipe_) return;
    paused_ = !paused_;
    gst_element_set_state(pipe_, paused_ ? GST_STATE_PAUSED : GST_STATE_PLAYING);
    if (paused_) clock_stop(); else clock_start();
}

void Recorder::stop() {
    if (!pipe_) return;
    if (paused_) toggle_pause();
    clock_stop();
    gst_element_send_event(pipe_, gst_event_new_eos());   // lets the muxer finish the file
    force_ = Glib::signal_timeout().connect([this] { finish(true, ""); return false; }, 4000);
}

void Recorder::finish(bool ok, const std::string &error) {
    if (!pipe_) return;
    force_.disconnect();
    int64_t ms = elapsed_ms();
    teardown();
    if (!ok) {
        // Keep real recordings for recovery at the next start; drop empty ones.
        if (ms < 500) g_unlink(part_.c_str());
        signal_error.emit(friendly(error));
        return;
    }
    if (std::rename(part_.c_str(), final_.c_str()) != 0) {
        signal_error.emit("The recording was made but could not be saved next to your notes. Free some disk "
                          "space; it is kept as " + part_ + " and will be recovered at the next start.");
        return;
    }
    signal_finished.emit(final_, ms);
}

gboolean Recorder::on_bus(GstBus *, GstMessage *msg, gpointer self) {
    auto *r = static_cast<Recorder *>(self);
    switch (GST_MESSAGE_TYPE(msg)) {
    case GST_MESSAGE_ELEMENT:
        if (double v = level_of(msg); v >= 0 && !r->paused_) r->signal_level.emit(v);
        break;
    case GST_MESSAGE_ERROR: {
        GError *err = nullptr;
        gst_message_parse_error(msg, &err, nullptr);
        std::string why = err ? err->message : "unknown";
        g_clear_error(&err);
        r->finish(false, why);
        break;
    }
    case GST_MESSAGE_EOS: r->finish(true, ""); break;
    default: break;
    }
    return TRUE;
}

// ---------------------------------------------------------------- Player

Player::~Player() { teardown(); }

void Player::teardown() {
    tick_.disconnect();
    if (watch_) g_source_remove(watch_);
    watch_ = 0;
    if (pipe_) {
        gst_element_set_state(pipe_, GST_STATE_NULL);
        gst_object_unref(pipe_);
    }
    pipe_ = nullptr;
    paused_ = false;
}

bool Player::play() {
    if (pipe_) {
        paused_ = false;
        gst_element_set_state(pipe_, GST_STATE_PLAYING);
        return true;
    }
    if (path_.empty() || !Glib::file_test(path_, Glib::FILE_TEST_EXISTS)) {
        signal_error.emit("This recording's file is missing:\n" + Glib::path_get_basename(path_));
        return false;
    }
    pipe_ = gst_element_factory_make("playbin", nullptr);
    if (!pipe_) {
        signal_error.emit("Playback is not available: the GStreamer playbin element is missing.");
        return false;
    }
    gchar *uri = gst_filename_to_uri(path_.c_str(), nullptr);
    g_object_set(pipe_, "uri", uri, "volume", volume_, nullptr);
    g_free(uri);
    GstElement *level = gst_element_factory_make("level", nullptr);
    if (level) {
        g_object_set(level, "interval", guint64(50000000), "post-messages", TRUE, nullptr);
        g_object_set(pipe_, "audio-filter", level, nullptr);
    }
    if (test_mode()) {
        GstElement *sink = gst_element_factory_make("fakesink", nullptr);
        g_object_set(sink, "sync", TRUE, nullptr);
        g_object_set(pipe_, "audio-sink", sink, nullptr);
    }
    GstBus *bus = gst_element_get_bus(pipe_);
    watch_ = gst_bus_add_watch(bus, &Player::on_bus, this);
    gst_object_unref(bus);
    if (gst_element_set_state(pipe_, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        teardown();
        signal_error.emit("Playback could not start. Check that the sound service is running.");
        return false;
    }
    tick_ = Glib::signal_timeout().connect([this] { poll(); return true; }, 100);
    return true;
}

void Player::pause() {
    if (!pipe_) return;
    paused_ = true;
    gst_element_set_state(pipe_, GST_STATE_PAUSED);
}

void Player::stop() {
    bool was = pipe_ != nullptr;
    teardown();
    if (was) signal_position.emit(0, 0);
}

void Player::seek(int64_t ms) {
    if (pipe_)
        gst_element_seek_simple(pipe_, GST_FORMAT_TIME,
                                GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE),
                                gint64(ms) * GST_MSECOND);
}

void Player::poll() {
    if (!pipe_) return;
    gint64 pos = 0, dur = 0;
    if (!gst_element_query_position(pipe_, GST_FORMAT_TIME, &pos)) pos = 0;
    if (!gst_element_query_duration(pipe_, GST_FORMAT_TIME, &dur)) dur = 0;
    signal_position.emit(pos / GST_MSECOND, dur / GST_MSECOND);
}

gboolean Player::on_bus(GstBus *, GstMessage *msg, gpointer self) {
    auto *p = static_cast<Player *>(self);
    switch (GST_MESSAGE_TYPE(msg)) {
    case GST_MESSAGE_ELEMENT:
        if (double v = level_of(msg); v >= 0 && !p->paused_) p->signal_level.emit(v);
        break;
    case GST_MESSAGE_ERROR: {
        GError *err = nullptr;
        gst_message_parse_error(msg, &err, nullptr);
        std::string why = err ? err->message : "unknown";
        g_clear_error(&err);
        p->teardown();
        p->signal_error.emit("Playback failed: " + why);
        break;
    }
    case GST_MESSAGE_EOS:
        p->teardown();
        p->signal_finished.emit();
        break;
    default: break;
    }
    return TRUE;
}

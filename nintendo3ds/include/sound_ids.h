#pragma once
namespace port3ds {
// Native sfxdata IDs occupy the original range. Private mission WAV strings
// use a separate range; the bank stores both without name/path lookup on 3DS.
constexpr unsigned campaign_sound_base=1200, audio_sound_limit=2300;
constexpr unsigned advisor_base_under_attack(unsigned race) { return race==0 ? 117u : race==2 ? 119u : 118u; }
constexpr unsigned advisor_forces_under_attack(unsigned race) { return race==0 ? 120u : race==2 ? 122u : 121u; }
}

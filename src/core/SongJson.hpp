// Movements — save and load a Song as JSON (jansson, as shipped with the Rack SDK).
#pragma once
#include <jansson.h>
#include "Engine.hpp"
#include "Song.hpp"

namespace mv {

static const int SONG_JSON_VERSION = 1;

// Returns a new reference.
json_t* songToJson(const Song& song);
// Missing or invalid fields keep their defaults. Returns false if root is not an object.
bool songFromJson(const json_t* root, Song& song);

json_t* playStateToJson(const PlayState& s);
void playStateFromJson(const json_t* root, PlayState& s);

} // namespace mv

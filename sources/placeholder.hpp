#pragma once

#include <obs-data.h>

namespace StreamUP {
namespace Placeholder {

// Registers the Placeholder source: a fixed-size holder that can show any
// other kind of source, or one that is already in OBS, and be swapped without
// losing its name, position, filters or animations.
void Register();

// The SetPlaceholder and GetPlaceholder WebSocket requests.
void SetRequest(obs_data_t *request, obs_data_t *response, void *);
void GetRequest(obs_data_t *request, obs_data_t *response, void *);

} // namespace Placeholder
} // namespace StreamUP

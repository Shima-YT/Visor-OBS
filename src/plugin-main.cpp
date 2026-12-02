// SPDX-License-Identifier: GPL-3.0-only
#include <obs-module.h>

void register_visor_source();

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("visor-obs", "en-US")

bool obs_module_load(void)
{
	register_visor_source();
	return true;
}

#pragma once
#include <lvgl.h>
#include "installer/FirmwareInstaller.h"

namespace DashboardScreen { lv_obj_t* create(); void launchSlot(int slot); }
namespace CatalogScreen { lv_obj_t* create(); lv_obj_t* createDetail(int index); }
namespace SlotManagerScreen { lv_obj_t* create(); }
namespace SettingsScreen { lv_obj_t* create(); }
namespace FileBrowserScreen { lv_obj_t* create(); }
namespace InstallScreen {
lv_obj_t* create();
// Asks for confirmation if the slot is occupied, starts the job and shows progress.
void startJob(const FirmwareInstaller::Job& job);
// Lets the user pick a slot first (job.slot is ignored).
void chooseSlotAndStart(const FirmwareInstaller::Job& job);
}
namespace AutoBootScreen { lv_obj_t* create(int slot); }

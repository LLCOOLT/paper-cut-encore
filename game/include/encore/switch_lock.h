#pragma once
// A few scripts run on threads of their own, beside the one that saves: a switch that is new moves the table which the save
// is walking through. Whoever changes the tables or writes them out has this lock meanwhile.

#include <mutex>

std::unique_lock<std::recursive_mutex> pce_LockSwitches();

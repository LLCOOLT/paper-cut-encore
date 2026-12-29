// One local user, who is always signed in.

#include "nn/account/account_Api.h"

void nn::account::Initialize() {}

bool nn::account::TryOpenPreselectedUser(UserHandle* handle) {
    *handle = UserHandle();
    handle->_data[0] = 1;
    return true;
}

nn::Result nn::account::GetUserId(Uid* uid, const UserHandle& handle) {
    uid->_data[0] = handle._data[0];
    uid->_data[1] = 0;
    return nn::Result();
}

#pragma once

#include <string>

namespace msg {
class Message;
}

namespace wld {
namespace fld {
namespace npc {
class Npc;
}
}  // namespace fld
}  // namespace wld

namespace who_speaks {

/** The name of the one a message's balloon points at, "" for one without a name or whose name is a secret. */
std::u16string GetSpeakerName(msg::Message& message);

/** The name of a character of the field, own or of its kind, "" for none. */
std::u16string GetNpcName(const wld::fld::npc::Npc& npc);

}  // namespace who_speaks

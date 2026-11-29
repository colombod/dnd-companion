// Each phase runs in a fresh process. Carry only the production store's opaque
// NVS value and FAT bank bytes for each synthetic character across the boundary.
#include "session_store.h"
#include <Preferences.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

constexpr uint32_t caster = 7, companion = 8;

void transfer(const std::string &path, std::vector<uint8_t> &bytes, bool save) {
    if (save && !bytes.empty()) {
        std::ofstream file(path, std::ios::binary);
        file.exceptions(std::ios::badbit | std::ios::failbit);
        file.write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
        file.close();
    } else if (save) {
        std::filesystem::remove(path);
    } else if (std::filesystem::exists(path)) {
        std::ifstream file(path, std::ios::binary);
        if (!file) throw std::runtime_error("Could not read fixture");
        bytes.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        if (file.bad()) throw std::runtime_error("Incomplete fixture");
    }
}

void transferSessions(bool save) {
    for (auto id : {caster, companion}) {
        std::string name = "s" + std::to_string(id);
        std::string key = "dnd-session/" + name;
        auto &nvs = Preferences::data[key];
        transfer(name, nvs, save);
        if (nvs.empty()) Preferences::data.erase(key);
        for (bool bank : {false, true}) {
            auto location = std::make_pair(id, bank);
            auto &bytes = sessionfiles::files[location];
            transfer(name + (bank ? "-b" : "-a"), bytes, save);
            if (bytes.empty()) sessionfiles::files.erase(location);
        }
    }
}

void checkSlots(uint32_t id, const session::Build &build, int expected) {
    int actual = session::remaining(build, session::read(id, build), 0);
    if (actual != expected)
        throw std::runtime_error("Character " + std::to_string(id) + " remaining slots: expected " +
                                 std::to_string(expected) + ", read " + std::to_string(actual));
}

void cast(uint32_t id, const session::Build &build) {
    if (const char *error = session::commit(id, build, {session::Op::Cast, 0}))
        throw std::runtime_error(error);
}

#if __has_include("pack_rules.h")
void resumeGame(const std::string &step, session::Build build) {
    using session::Change;
    using session::Op;
    const pack::Item scroll{42, 1, 0, 0, false};
    build.bag.book = &scroll;
    build.bag.find = [](const void *book, uint32_t id, pack::Item &out) {
        const auto &item = *static_cast<const pack::Item *>(book);
        if (id != item.id) return false;
        out = item;
        return true;
    };
    build.bag.money[0] = 20;
    if (step == "resume-play") {
        auto apply = [&](uint32_t id, Change change, int amount = 0) {
            change.amount = amount;
            if (const char *error = session::commit(id, build, change)) throw std::runtime_error(error);
        };
        apply(companion, {Op::SetMaxHP}, 21);
        apply(caster, {Op::SetMaxHP}, 43);
        apply(caster, {Op::GrantTemp}, 2);
        apply(caster, {Op::TakeHit}, 6);
        cast(caster, build);
        apply(caster, {Op::Coin, 0}, -20);
        apply(caster, {Op::StartTurn});
        Change use{Op::ItemUse};
        use.itemId = scroll.id;
        use.timing = pack::Timing::Action;
        apply(caster, use);
        return;
    }
    auto resumed = session::read(caster, build);
    checkSlots(caster, build, 2);
    if (resumed.hp.current != 39 || resumed.hp.maximum != 43 || resumed.temp != 0 ||
        pack::stock(resumed.bag, scroll) != 0 || pack::balance(resumed.bag, build.bag, 0) != 0 ||
        !resumed.turn.tracking || resumed.turn.used != pack::timingMask(pack::Timing::Action))
        throw std::runtime_error("Committed play state changed across restart");
    auto other = session::read(companion, build);
    checkSlots(companion, build, 3);
    if (other.hp.current != 21 || other.hp.maximum != 21 || other.turn.tracking ||
        pack::stock(other.bag, scroll) != 1 || pack::balance(other.bag, build.bag, 0) != 20)
        throw std::runtime_error("The second character changed across restart");
    session::Op last;
    if (!session::last(caster, last) || last != Op::ItemUse || !session::undo(caster))
        throw std::runtime_error("Last inventory transaction could not be undone after restart");
    const auto undone = session::read(caster, build);
    if (pack::stock(undone.bag, scroll) != 1 || undone.turn.used != 0 || undone.hp.current != 39 ||
        session::remaining(build, undone, 0) != 2)
        throw std::runtime_error("Undo after restart did not restore the item and action together");
}
#endif

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const std::string step = argv[1];
    try {
        session::Build build{};
        build.limit[0] = 3;
        transferSessions(false);
#if __has_include("pack_rules.h")
        if (step == "resume-play" || step == "resume-check") {
            resumeGame(step, build);
            transferSessions(true);
            return 0;
        }
#endif
        if (step == "seed") {
            cast(caster, build);
            cast(companion, build);
            cast(companion, build);
        } else if (step == "protect-extension") {
            // Launch firmware reads exact-size banks. Exercise its real write
            // paths on the extended file before the candidate reopens it.
            if (!session::commit(caster,build,{session::Op::Cast,0}) || session::undo(caster))
                throw std::runtime_error("Pre-extension writer changed an extended session");
            checkSlots(companion,build,1);
#if __has_include("character_fields.h")
        } else if (step == "extend") {
            const uint8_t future[]={0x11,0,0xff};
            if(auto error=session::commit(caster,build,{session::Op::Cast,0},{{0xef01,future,sizeof(future)}}))
                throw std::runtime_error(error);
            checkSlots(caster,build,1);
        } else if (step == "play-with-unknown") {
            cast(caster,build);
            checkSlots(caster,build,0);
        } else if (step == "verify-extension" || step == "verify-protected") {
            auto checkField=[&](bool present){
                const uint8_t expected[]={0x11,0,0xff};
                character::Fields fields;
                if(!session::readFields(caster,fields))throw std::runtime_error("Could not read optional fields");
                unsigned len=0;auto value=fields.get(0xef01,len);
                if(present ? !value || len!=sizeof(expected) || memcmp(value,expected,len) : value!=nullptr)
                    throw std::runtime_error("Unknown feature value changed");
            };
            bool played=step=="verify-extension";
            checkSlots(caster,build,played?0:1);
            checkField(true);
            if(!session::undo(caster))throw std::runtime_error("Extended Undo missing");
            checkSlots(caster,build,played?1:2);
            checkField(played);
            checkSlots(companion,build,1);
#endif
        } else {
            checkSlots(companion, build, 1);
            if (step == "play") {
                checkSlots(caster, build, 2);
                cast(caster, build);
                checkSlots(caster, build, 1);
            } else if (step == "restore") {
                checkSlots(caster, build, 1);
                session::Op op;
                if (!session::last(caster, op) || op != session::Op::Cast || !session::undo(caster))
                    throw std::runtime_error("Restored firmware could not undo the new cast");
                checkSlots(caster, build, 2);
            } else if (step == "reopen") {
                checkSlots(caster, build, 2);
                session::Op op;
                if (session::last(caster, op)) throw std::runtime_error("Undo remained after reopening");
            } else return 2;
        }
        transferSessions(true);
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

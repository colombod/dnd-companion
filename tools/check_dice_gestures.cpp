#include "../firmware/Companion/dice_gestures.h"
#include "../firmware/Companion/pool_layout.h"
#include <cassert>
#include "../firmware/Companion/rim.h"
#include <iostream>

int main() {
    for(int dx=-60;dx<=60;++dx)for(int dy=-60;dy<=60;++dy){
        const auto move=dial::classifyGesture(dx,dy);
        assert(move.tap+move.back+(move.pageStep!=0)<=1);
        assert(move.back==(dy<=-42 && -dy>std::abs(dx)));
        assert(move.tap==(std::abs(dx)<=18 && std::abs(dy)<=18));
        int step=std::abs(dx)>=42 && std::abs(dx)>std::abs(dy)?(dx<0?1:-1):0;
        assert(move.pageStep==step);
        assert(move.returns(180,316)==(move.back || move.tap));
        assert(move.returns(180,180)==move.back);
    }

    const uint8_t empty[7]{}, mixed[]{0,3,1,0,0,0,0}, eight[]{1,2,1,1,1,1,1}, many[]{1,94,1,1,1,1,1};
    assert(rollanim::PoolLayout(empty).count==0);
    for(const auto *pool:{mixed,eight,many}){
        rollanim::PoolLayout layout(pool);
        assert(layout.count==(pool==mixed?4:pool==eight?8:7));
        uint8_t shown[7]{};
        for(int i=0;i<layout.count;++i){
            const auto &tile=layout.tiles[i];shown[tile.type]+=tile.quantity;
            assert(tile.x>=80 && tile.x<=280 && tile.y>=142 && tile.y<=213);
            for(int j=0;j<i;++j)assert(tile.x!=layout.tiles[j].x || tile.y!=layout.tiles[j].y);
        }
        for(int type=0;type<7;++type)assert(shown[type]==pool[type]);
    }
    play::DieHold hold;
    hold.begin(1, 0);
    for (unsigned now = 0; now <= 1600; now++)
        assert(hold.due(1, now) == (now == 500 || now == 1000 || now == 1500));
    assert(hold.consumed && !hold.due(-1, 1800) && !hold.due(1, 2100));
    hold.begin(2, 2200);
    assert(!hold.due(3, 2600) && !hold.due(2, 3000) && !hold.consumed);
    hold.begin(1, UINT32_MAX - 250);
    assert(!hold.due(1, 248) && hold.due(1, 249));
    assert(hold.due(1, 2800) && !hold.due(1, 2801));

    play::SpinMotion spin;
    spin.begin(1, 0);
    auto slow = spin.duration();
    spin.sample(1, 155);
    assert(spin.duration() == slow && spin.direction == 1);
    spin.sample(1, 175);
    assert(spin.duration() > slow && spin.duration() < 800);
    spin.begin(-1, 900);
    assert(spin.direction == -1 && spin.duration() == slow);
    spin.sample(-4, 980);
    assert(spin.strength == 4 && spin.direction == -1);
    spin.sample(1, 1200);
    assert(spin.direction == -1);
    std::cout << "Swipe directions, tap and return areas, continuous hold, drift, clock wrap and spin envelopes passed.\n";
}

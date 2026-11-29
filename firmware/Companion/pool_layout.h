#pragma once
#include <cstdint>

namespace rollanim {
struct PoolTile {
    uint8_t type, quantity;
    int x, y;
};
struct PoolLayout {
    static constexpr int capacity=8;
    PoolTile tiles[capacity]{};
    int count=0;

    explicit PoolLayout(const uint8_t *pool){
        int total=0;
        for(int type=0;type<7;++type)total+=pool[type];
        for(int type=0;type<7;++type){
            if(total>capacity){
                if(pool[type])tiles[count++]={uint8_t(type),pool[type],0,0};
            }else{
                for(int copy=0;copy<pool[type];++copy)tiles[count++]={uint8_t(type),1,0,0};
            }
        }
        const int firstRow=count<=4?count:(count+1)/2;
        for(int i=0;i<count;++i){
            const bool second=i>=firstRow;
            const int column=second?i-firstRow:i;
            const int columns=second?count-firstRow:firstRow;
            tiles[i].x=180+(2*column-columns+1)*33;
            tiles[i].y=count<=4?174:second?213:142;
        }
    }
};
}

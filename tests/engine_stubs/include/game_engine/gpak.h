#pragma once
#include "game_engine/reader.h"
#include <cstddef>
#include <cstdint>
namespace game_engine {
constexpr std::uint16_t AssetTypeSprite565=1, AssetTypePcm16=2, AssetFlagTransparency=1;
constexpr std::size_t MaxAssets=128;
struct SpriteInfo {
 std::uint32_t id=0,data_offset=0,data_size=0;
 std::uint16_t width=0,height=0,transparent_color=0;
 bool has_transparency=false;
};
struct PcmInfo {
 std::uint32_t id=0,data_offset=0,data_size=0,frame_count=0;
 std::uint16_t sample_rate=0,channels=0;
};
class Gpak {
public:
 bool open(Reader);bool valid()const{return reader_.valid()&&count_!=0;}
 bool find_sprite(std::uint32_t,SpriteInfo&)const;
 bool load_sprite(const SpriteInfo&,std::uint16_t*,std::size_t)const;
 bool read_sprite_row(const SpriteInfo&,std::uint16_t,std::uint16_t*,std::size_t)const;
 bool find_pcm(std::uint32_t,PcmInfo&)const;
 bool load_pcm(const PcmInfo&,std::int16_t*,std::size_t)const;
private:
 bool resolve_sprite(const SpriteInfo&,SpriteInfo&)const;
 Reader reader_{};std::uint32_t directory_=0;std::uint16_t count_=0;
};
}
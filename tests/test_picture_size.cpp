#include "tgl/support/picture_sprite.h"

#include "test.h"

using tgl::picture_size;
using tgl::PictureSize;

TEST(picture_size_dds) {
    unsigned char header[tgl::kPictureHeaderBytes] = {'D', 'D', 'S', ' ', 124};
    header[12] = 138; // height
    header[16] = 0x3E;
    header[17] = 0x01; // width 318
    PictureSize size = picture_size(header, sizeof(header));
    CHECK(size.width == 318 && size.height == 138);
}

TEST(picture_size_tga) {
    unsigned char header[tgl::kPictureHeaderBytes] = {};
    header[2] = 2;
    header[12] = 0x09;
    header[13] = 0x02; // width 521
    header[14] = 203;
    header[16] = 32;
    PictureSize size = picture_size(header, sizeof(header));
    CHECK(size.width == 521 && size.height == 203);
}

TEST(picture_size_unknown) {
    unsigned char header[tgl::kPictureHeaderBytes] = {'P', 'N', 'G'};
    CHECK(picture_size(header, sizeof(header)).width == 0);
    header[2] = 2;
    header[16] = 32;
    CHECK(picture_size(header, 10).width == 0);
}

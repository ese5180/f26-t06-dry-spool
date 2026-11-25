#include <zephyr/ztest.h>
#include <errno.h>
#include "spool_tag.h"
#include <string.h>

static uint8_t bytes[T2_CAPACITY];
static struct spool_tag tag;
static void fresh(void *fixture)
{
	ARG_UNUSED(fixture);
	memset(bytes,0,sizeof(bytes));
	struct tag_record rec;
	zassert_ok(type2_format(bytes,sizeof(bytes),&rec));
	zassert_ok(spool_tag_open(bytes,sizeof(bytes),&tag));
}
ZTEST_SUITE(ntag,NULL,NULL,fresh,NULL,NULL);
ZTEST(ntag, test_metadata_round_trip)
{
	uint8_t blue[]={0,0x40,0xff};
	zassert_ok(spool_set_bytes(&tag,SPOOL_COLOR,blue,3));
	zassert_ok(spool_set_bytes(&tag,SPOOL_NAME,"Test",4));
	zassert_ok(spool_set_bytes(&tag,SPOOL_BRAND,"Lab",3));
	zassert_ok(spool_set_number(&tag,SPOOL_TYPE,1));
	zassert_ok(spool_set_number(&tag,SPOOL_DIAMETER,1.75));
	zassert_ok(spool_set_number(&tag,SPOOL_NOZZLE_MIN,210));
	zassert_ok(spool_set_number(&tag,SPOOL_BED_MAX,65));
	zassert_ok(spool_tag_open(bytes,sizeof(bytes),&tag));
	double v;
	zassert_ok(spool_tag_number(tag.main,SPOOL_DIAMETER,&v)); zassert_true(v==1.75);
	struct tag_slice s;
	zassert_ok(spool_tag_bytes(tag.main,SPOOL_COLOR,false,&s)); zassert_equal(s.size,3);
	zassert_mem_equal(s.data,blue,3);
}
ZTEST(ntag, test_scale_independent_remaining)
{
	zassert_equal(spool_set_remaining(&tag,800),-ENOENT);
	zassert_ok(spool_set_number(&tag,SPOOL_NOMINAL,1000));
	zassert_ok(spool_set_number(&tag,SPOOL_FULL,990));
	zassert_ok(spool_set_number(&tag,SPOOL_EMPTY,200));
	zassert_ok(spool_set_remaining(&tag,820));
	double v;
	zassert_ok(spool_get_remaining(&tag,&v)); zassert_true(v==620);
	zassert_ok(spool_tag_number(tag.aux,0,&v)); zassert_true(v==370);
	zassert_equal(spool_set_remaining(&tag,199),-ERANGE);
	zassert_equal(spool_set_remaining(&tag,1191),-ERANGE);
}
ZTEST(ntag, test_unknown_fields_and_neighbor_records)
{
	const uint8_t map[]={0xa2,0x18,100,0x82,0x42,0xf1,0xf2,0x21,8,0};
	memcpy(tag.main.data,map,sizeof(map));
	zassert_ok(spool_set_number(&tag,SPOOL_TYPE,1));
	zassert_ok(spool_set_number(&tag,SPOOL_TYPE,2));
	zassert_mem_equal(tag.main.data+1,map+1,sizeof(map)-1);
	memmove(bytes+4,bytes,sizeof(bytes)-4);
	memcpy(bytes,(uint8_t[]){0xfd,2,0xab,0xcd},4);
	zassert_ok(spool_tag_open(bytes,sizeof(bytes),&tag));
	zassert_ok(spool_set_number(&tag,SPOOL_FULL,1000));
	zassert_equal(bytes[2],0xab);
}
ZTEST(ntag, test_malformed_and_protected)
{
	struct tag_record rec;
	zassert_equal(type2_format(bytes,sizeof(bytes),&rec),-EEXIST);
	zassert_equal(type2_find(bytes,8,&rec),-EBADMSG);
	tag.main.data[0]=0xa2;
	tag.main.data[3]=SPOOL_PROTECTION;
	tag.main.data[4]=1;
	zassert_equal(spool_set_number(&tag,SPOOL_TYPE,1),-EACCES);
	tag.main.data[4]=0;
	tag.main.data[0]=0xff;
	zassert_equal(spool_tag_open(bytes,sizeof(bytes),&tag),-EBADMSG);
	memset(bytes,0,sizeof(bytes)); bytes[0]=3; bytes[1]=255; bytes[2]=255; bytes[3]=255;
	zassert_equal(type2_find(bytes,sizeof(bytes),&rec),-EBADMSG);
}
ZTEST(ntag, test_resume_only_matching_blank_format)
{
	struct tag_record rec=tag.record;
	bytes[1]=0;
	memset(bytes+8,0,4);
	zassert_ok(type2_format(bytes,sizeof(bytes),&rec));
	bytes[1]=0; bytes[15]^=0x42;
	zassert_equal(type2_format(bytes,sizeof(bytes),&rec),-EEXIST);
}

#include <assert.h>
#include "control/fan.h"
#include "control/fan_limits.h"
#include <string.h>

int main(void)
{
	/* The same humidity inside the band must keep either prior state. */
	assert(!fan_requested_on(false, true, 35000, 30, 40));
	assert(fan_requested_on(true, true, 35000, 30, 40));
	assert(!fan_requested_on(false, true, 39999, 30, 40));
	assert(fan_requested_on(false, true, 40000, 30, 40));
	assert(fan_requested_on(true, true, 30001, 30, 40));
	assert(!fan_requested_on(true, true, 30000, 30, 40));
	assert(!fan_requested_on(true, false, 99000, 30, 40));
	assert(fan_mode_output(FAN_ON, false, true, 10000, 30, 40));
	assert(!fan_mode_output(FAN_OFF, true, true, 80000, 30, 40));
	assert(fan_mode_output(FAN_AUTO, false, true, 80000, 30, 40));
	assert(!fan_mode_output(FAN_AUTO, true, true, 10000, 30, 40));
	struct profile p={.rh_off=7,.rh_on=12};
	struct fan_limits v=fan_limits_for(&p,1);
	assert(v.on==20 && v.off==15 && !strcmp(v.source,"material"));
	v=fan_limits_for(&p,0); assert(v.on==30 && v.off==25);
	v=fan_limits_for(&p,-1); assert(v.on==40 && v.off==30);
	p.custom_rh=1; v=fan_limits_for(&p,1); assert(v.on==12 && v.off==7);
	return 0;
}

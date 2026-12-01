#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "include/eu3.h"

static unsigned assertions;
#define CHECK(x) do { ++assertions; if(!(x)) { fprintf(stderr,"control line %d: %s\n",__LINE__,#x); exit(1); } } while(0)

static void init(void)
{
    memset(&application,0,sizeof(application));
    memset(&settings,0,sizeof(settings));
    memset(&telemetry,0,sizeof(telemetry));
    settings_defaults(); app_init();
    telemetry.online=1;
    application.clock_valid=1; application.minute=60;
    settings.stop_contact=STOP_DISABLED;
    settings.input=INPUT_OFF;
    /* These cases seed an already running UI/session, then change source.
       Service its Off source once to finish power-on contact initialization.
       Dedicated BEN5 contact-boot tests exercise the actual pending startup. */
    app_contacts(0);
    settings.prime_minutes[0]=settings.prime_minutes[1]=0;
    application.settings_dirty=0;
}

static void source_and_permission(void)
{
    u8 mode, source, destination, permission, selection;
    u32 value;
    for(mode=0;mode<2;++mode) for(source=0;source<4;++source)
    for(destination=0;destination<4;++destination) for(permission=0;permission<2;++permission)
    for(selection=0;selection<=4;++selection) {
        init(); settings.mode=mode; settings.input=source;
        settings.analog_enabled=permission; settings.selected=selection;
        application.target=mode?2400:80; application.motor_requested=1;
        application.prime_seconds=37;
        app_set_input(destination);
        CHECK(settings.mode==mode && settings.input==destination);
        CHECK(settings.analog_enabled==permission);
        if(destination!=source && destination>=INPUT_VOLTAGE) {
            CHECK(settings.selected==SELECT_STOP);
            CHECK(application.target==0 && !application.motor_requested && !application.prime_seconds);
            /* A second service without a fresh sample cannot reuse the
               previous source's ADC demand or manual preset. */
            app_evaluate(); CHECK(application.target==0);
        } else {
            CHECK(settings.selected==selection && application.prime_seconds==37);
            CHECK(application.target==(mode?2400:80));
        }
        dp_get(157,&value); CHECK(value==(u32)(destination>=2 && permission));
    }
    init(); CHECK(settings.analog_enabled==1); dp_get(157,&value); CHECK(value==0);
    settings.input=INPUT_VOLTAGE;
    CHECK(dp_set(157,DP_BOOL,0)); CHECK(settings.analog_enabled==0);
    CHECK(dp_set(157,DP_BOOL,1)); CHECK(settings.analog_enabled==1);
    CHECK(settings.selected==0 && application.target==0 && !application.motor_requested);
    app_inputs(0,7000,12000); CHECK(application.motor_requested);
    application.prime_seconds=111; application.target=2750;
    CHECK(dp_set(157,DP_BOOL,1)); CHECK(application.prime_seconds==111 && application.target==2750);
    CHECK(dp_set(156,DP_ENUM,INPUT_VOLTAGE)); CHECK(application.prime_seconds==111 && application.target==2750);
    CHECK(dp_set(157,DP_BOOL,0)); CHECK(!application.target && !application.motor_requested && !application.prime_seconds);
}

static void analog_selection(void)
{
    u8 mode,input,request;
    u32 actual;
    for(mode=0;mode<2;++mode) for(input=2;input<4;++input) for(request=0;request<=4;++request) {
        init(); settings.mode=mode; settings.input=input; settings.selected=0;
        settings.analog_enabled=1;
        app_inputs(0,7000,12000); CHECK(application.motor_requested);
        application.prime_seconds=27;
        actual=application.target;
        CHECK(dp_set(121,DP_ENUM,request)); CHECK(settings.selected==0);
        if(request==0) CHECK(!settings.analog_enabled && !application.target && !application.prime_seconds);
        else CHECK(settings.analog_enabled && application.target==actual && application.prime_seconds==27);
    }
    for(input=2;input<4;++input) {
        init(); settings.input=input;
        settings.analog_enabled=0;
        app_resume(); CHECK(settings.analog_enabled && settings.selected==0 && !application.target);
        app_inputs(0,0,0); CHECK(!application.motor_requested && !application.target);
        app_inputs(0,7000,12000); CHECK(application.motor_requested);
        app_stop(0); CHECK(!application.motor_requested && !application.target && !settings.analog_enabled);
        /* Retained illegal ownership is normalized before safety gates. */
        settings.selected=SELECT_AUTO; settings.analog_enabled=0;
        application.target=2800; application.motor_requested=1; application.prime_seconds=34;
        telemetry.online=0; app_evaluate();
        CHECK(settings.selected==0 && !application.target && !application.motor_requested && !application.prime_seconds);
    }
}

static void local_and_app_mode(void)
{
    u8 mode,input,preset,automatic,changed,prime;
    u16 target;
    for(mode=0;mode<2;++mode) for(input=0;input<2;++input) for(preset=1;preset<=3;++preset)
    for(automatic=0;automatic<2;++automatic) for(changed=0;changed<2;++changed)
    for(prime=0;prime<2;++prime) {
        init(); settings.mode=mode; settings.input=input;
        settings.schedule[0][preset-1].enabled=settings.schedule[1][preset-1].enabled=1;
        settings.schedule[0][preset-1].end=settings.schedule[1][preset-1].end=1439;
        app_select(automatic?SELECT_AUTO:preset);
        if(automatic) { CHECK(!application.motor_requested && !application.target); app_second(); }
        CHECK(application.motor_requested);
        application.prime_seconds=prime?120:0;
        if(prime) application.target=settings.prime_target[mode];
        target=application.target;
        application.settings_dirty=0;
        app_set_local_mode(changed?!mode:mode);
        CHECK(settings.mode==(changed?!mode:mode));
        CHECK(settings.selected==(automatic?SELECT_AUTO:preset));
        CHECK(application.motor_requested);
        if(changed) {
            CHECK(!application.prime_seconds && application.settings_dirty);
            CHECK(application.target==(automatic?settings.schedule[!mode][preset-1].target:settings.preset[!mode][preset-1]));
        } else {
            CHECK(application.prime_seconds==(prime?120:0) && application.target==target);
            CHECK(!application.settings_dirty);
        }
    }
    for(mode=0;mode<2;++mode) for(input=0;input<4;++input) for(automatic=0;automatic<2;++automatic) {
        init(); settings.mode=mode; settings.input=input;
        settings.selected=automatic?SELECT_AUTO:2;
        settings.analog_enabled=1;
        application.motor_requested=1; application.target=mode?2400:80; application.prime_seconds=52;
        CHECK(dp_set(102,DP_ENUM,mode));
        CHECK(application.motor_requested && application.prime_seconds==52);
        CHECK(!application.ui_exit_request);
        CHECK(dp_set(102,DP_ENUM,!mode));
        CHECK(settings.mode==!mode && settings.selected==SELECT_STOP);
        CHECK(!application.motor_requested && !application.target && !application.prime_seconds);
        CHECK(application.settings_dirty);
        CHECK(application.ui_exit_request);
        CHECK(settings.analog_enabled==(input<2));
    }
}

static void safety_and_invalid(void)
{
    u8 mode,input,status,id;
    Settings saved;
    Application before;
    for(mode=0;mode<2;++mode) for(input=2;input<4;++input) for(status=0;status<=14;++status) {
        init(); settings.mode=mode; settings.input=input; telemetry.driver_status=status;
        app_inputs(0,7000,12000);
        if(status==5 || (status>=10 && status<=13)) CHECK(!application.target && !application.motor_requested);
        else CHECK(application.motor_requested);
        telemetry.online=0; app_evaluate(); CHECK(!application.target && !application.motor_requested);
    }
    init(); app_select(2); application.prime_seconds=51;
    saved=settings; before=application;
    app_set_input(4); app_set_local_mode(2); app_set_analog_enabled(2); app_select(5);
    CHECK(!memcmp(&saved,&settings,sizeof(saved)) && !memcmp(&before,&application,sizeof(before)));
    CHECK(!dp_set(102,DP_ENUM,2)); CHECK(!dp_set(121,DP_ENUM,5)); CHECK(!dp_set(156,DP_ENUM,256));
    CHECK(!dp_set(157,DP_BOOL,2)); CHECK(!dp_set(122,DP_ENUM,0)); CHECK(!dp_set(102,DP_BOOL,1));
    CHECK(!memcmp(&saved,&settings,sizeof(saved)) && !memcmp(&before,&application,sizeof(before)));
    CHECK(dp_set(157,DP_BOOL,0)); CHECK(!memcmp(&saved,&settings,sizeof(saved)));
    CHECK(dp_set(111,DP_ENUM,3)); CHECK(settings.prime_minutes[0]==3 && settings.prime_minutes[1]==3);
    CHECK(dp_set(119,DP_ENUM,7)); CHECK(settings.prime_minutes[0]==7 && settings.prime_minutes[1]==7);
    CHECK(settings_valid(&settings)); settings.prime_minutes[0]=8; CHECK(!settings_valid(&settings));
    for(id=105;id<=115;++id) if(id<=107 || id>=113) {
        init(); app_select(id<110?id-104:id-112);
        application.prime_seconds=71;
        saved=settings; before=application;
        CHECK(dp_set(id,DP_BOOL,0));
        CHECK(!memcmp(&saved,&settings,sizeof(saved)) && !memcmp(&before,&application,sizeof(before)));
        app_select(SELECT_AUTO); app_second(); saved=settings; before=application;
        CHECK(dp_set(id,DP_BOOL,1));
        CHECK(!memcmp(&saved,&settings,sizeof(saved)) && !memcmp(&before,&application,sizeof(before)));
    }
}

static void analogue_numeric_boundaries(void)
{
    u8 mode,input;
    for(mode=0;mode<2;++mode) for(input=2;input<4;++input) {
        init(); settings.mode=mode; settings.input=input;
        app_inputs_raw(0,2000,2000);
        CHECK(application.analog_mv==4880 && application.analog_ua==9980);
        CHECK(application.target==(input==2?(mode?1400:48):(mode?1050:37)));
        app_inputs_raw(0,4095,4095); CHECK(application.target==(mode?2850:100));
        app_inputs_raw(0,0,0); CHECK(!application.motor_requested && !application.target);
        app_inputs(0,360,4550); CHECK(!application.motor_requested);
        app_inputs(0,370,4560); CHECK(application.motor_requested);
        CHECK(application.target==(mode?1000:5));
        app_inputs(0,330,4490); CHECK(application.motor_requested && application.target==(mode?1000:5));
        app_inputs(0,320,4480); CHECK(!application.motor_requested && !application.target);
        app_inputs(0,330,4490); CHECK(!application.motor_requested);
        app_set_analog_enabled(0);
        app_inputs_raw(0,4095,4095); CHECK(!application.motor_requested && !application.target);
    }
}

static void menu_auto_hold(void)
{
    init(); settings.schedule[0][0].enabled=1; settings.schedule[0][0].end=1439;
    app_select(SELECT_AUTO); CHECK(!application.target && !application.motor_requested);
    app_evaluate(); CHECK(!application.target);
    app_second(); CHECK(application.active_schedule==1 && application.target==60);
    app_set_menu_hold(1);
    settings.schedule[0][0].enabled=0;
    settings.schedule[0][0].target=55;
    settings.schedule[0][0].start=120; settings.schedule[0][0].end=180;
    app_second(); CHECK(application.active_schedule==1 && application.target==55);
    application.prime_seconds=2;
    app_second(); CHECK(application.prime_seconds==1 && application.target==100);
    app_second(); CHECK(!application.prime_seconds && application.target==55);
    telemetry.driver_status=11; app_second(); CHECK(!application.target && !application.motor_requested);
    telemetry.driver_status=0; app_second(); CHECK(application.target==55);
    app_set_menu_hold(0); CHECK(application.target==55);
    app_second(); CHECK(!application.target && !application.motor_requested);
    /* Enabling a previously inactive interval in setup does not start it. */
    app_set_menu_hold(1); settings.schedule[0][1].enabled=1; settings.schedule[0][1].end=1439;
    app_second(); CHECK(!application.target && !application.motor_requested);
    app_set_menu_hold(0); app_second(); CHECK(application.target==80 && application.active_schedule==2);
    /* The local mode helper uses the held index even if the new mode's
       interval is disabled. Release itself does not execute the scheduler. */
    app_set_menu_hold(1); app_set_local_mode(MODE_SPEED);
    CHECK(application.target==2400 && application.active_schedule==2);
    app_set_menu_hold(0); CHECK(application.target==2400);
    app_second(); CHECK(!application.target);
}

static void menu_analogue_hold(void)
{
    u8 mode, input;
    u16 before, after;
    for(mode=0;mode<2;++mode) for(input=2;input<4;++input) {
        init(); settings.mode=mode; settings.input=input;
        app_inputs_raw(0,2000,2000); before=application.target;
        CHECK(application.motor_requested);
        app_set_menu_hold(1);
        app_inputs_raw(0,4095,4095); CHECK(application.target==before);
        application.prime_seconds=2;
        app_second(); CHECK(application.target==settings.prime_target[mode] && application.prime_seconds==1);
        app_second(); CHECK(application.target==before && !application.prime_seconds);
        app_set_local_mode(!mode);
        after=mode?100:2850;
        CHECK(application.target==after && !application.prime_seconds);
        app_set_menu_hold(0); CHECK(application.target==after);
        app_set_menu_hold(1); app_stop(1);
        CHECK(!application.target && !application.motor_requested);
        app_resume(); app_inputs_raw(0,4095,4095);
        CHECK(!application.target && !application.motor_requested);
        app_set_menu_hold(0); app_inputs_raw(0,4095,4095);
        CHECK(application.target==after && application.motor_requested);
    }
}

static void contacts_settle(u8 contacts)
{
    u8 i;
    for(i=0;i<52;++i) app_contacts(contacts);
}

static void digital_stop_latch(void)
{
    u8 kind, mode, i, id, source, stop, automatic, value;
    u8 ids[6]={105,106,107,113,114,115};
    for(kind=0;kind<2;++kind) for(mode=0;mode<2;++mode) {
        init(); settings.mode=mode;settings.input=INPUT_DIO;settings.stop_contact=kind;
        app_select(1); contacts_settle(kind==STOP_OPEN?1:0);
        for(i=0;i<50;++i) {
            app_contacts(kind==STOP_OPEN?5:4); CHECK(settings.selected==1);
        }
        app_contacts(kind==STOP_OPEN?5:4); CHECK(settings.selected==2);
        app_contacts(kind==STOP_OPEN?5:4); /* Equal accepted sample resets count. */
        contacts_settle(kind==STOP_OPEN?4:5);
        CHECK(!settings.selected && !application.target && application.external_stop);
        CHECK(dp_set(105,DP_BOOL,1)); CHECK(!settings.selected && !application.target);
        app_select(3); CHECK(!settings.selected && !application.target);
        contacts_settle(kind==STOP_OPEN?1:0);
        CHECK(!settings.selected && !application.target && !application.external_stop);
        contacts_settle(kind==STOP_OPEN?5:4); CHECK(settings.selected==2);
        CHECK(dp_set(105,DP_BOOL,1)); CHECK(settings.selected==1);
        contacts_settle(kind==STOP_OPEN?5:4); CHECK(settings.selected==1); /* Held input doesn't undo manual override. */
        contacts_settle(kind==STOP_OPEN?1:0); CHECK(settings.selected==1); /* CL/OP latch last demand. */
    }
    init(); settings.input=INPUT_DIO;settings.stop_contact=STOP_DISABLED;
    app_select(1);app_contacts(0);CHECK(settings.selected==1 && application.motor_requested);
    app_contacts(4);CHECK(settings.selected==2);
    app_contacts(0);CHECK(!settings.selected && !application.target && application.external_stop);
    CHECK(dp_set(105,DP_BOOL,1));CHECK(!settings.selected);
    app_contacts(0);CHECK(!application.external_stop);
    CHECK(dp_set(105,DP_BOOL,1));CHECK(settings.selected==1);
    app_set_menu_hold(1);app_contacts(8);CHECK(settings.selected==1);
    app_set_menu_hold(0);app_contacts(8);CHECK(settings.selected==3);
    /* SourceOff clears the latch only at its service, matching3306. */
    app_contacts(0);CHECK(application.external_stop);
    app_set_input(INPUT_OFF);CHECK(dp_set(105,DP_BOOL,1));CHECK(!settings.selected);
    app_contacts(0);CHECK(dp_set(105,DP_BOOL,1));CHECK(settings.selected==1);
    /* Inputs accepted duringAuto do not select a digitalpreset. Repeating
       DP165 invalidates those accepted ports and permits the next rescan. */
    init(); settings.input=INPUT_DIO;settings.stop_contact=STOP_CLOSED;
    app_select(SELECT_AUTO);contacts_settle(4);
    app_select(1);contacts_settle(4);CHECK(settings.selected==1);
    CHECK(dp_set(165,DP_ENUM,STOP_CLOSED));
    for(i=0;i<50;++i) { app_contacts(4);CHECK(settings.selected==1); }
    app_contacts(4);CHECK(settings.selected==2);
    /* Native BOOL matrix independently generated by probe_bool_stop.py. */
    for(id=0;id<6;++id) for(mode=0;mode<2;++mode) for(source=0;source<4;++source)
    for(stop=0;stop<2;++stop) for(automatic=0;automatic<2;++automatic) for(value=0;value<2;++value) {
        init();settings.mode=mode;settings.input=source;
        settings.selected=automatic?SELECT_AUTO:SELECT_STOP;
        application.external_stop=stop;
        CHECK(dp_set(ids[id],DP_BOOL,value));
        if(source<2 && !stop && !automatic && value) {
            CHECK(settings.selected==(id%3)+1 && application.motor_requested);
        } else CHECK(settings.selected==(automatic?SELECT_AUTO:SELECT_STOP) && !application.motor_requested);
    }
}

int main(void)
{
    source_and_permission(); analog_selection(); local_and_app_mode(); safety_and_invalid();
    analogue_numeric_boundaries(); menu_auto_hold(); menu_analogue_hold();
    digital_stop_latch();
    printf("PASS v2 control: %u assertions\n",assertions);
    return 0;
}

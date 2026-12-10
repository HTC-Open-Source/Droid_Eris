/*
 * Copyright (C) 2008 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#define LOG_TAG "bluedroid"

#include <errno.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/stat.h>

#include <cutils/log.h>
#include <cutils/properties.h>

#include <bluetooth/bluetooth.h>
#include <bluetooth/hci.h>
#include <bluetooth/hci_lib.h>

#include <bluedroid/bluetooth.h>

#ifdef BT_ALT_STACK
#include <btld_prop.h>
#endif

#ifndef HCI_DEV_ID
#define HCI_DEV_ID 0
#endif

#define HCID_START_DELAY_SEC   3
#define HCID_STOP_DELAY_USEC 500000

#ifdef BT_ALT_STACK
#define PROPERTY_CHECK_DELAY_US 500000
#define BTLIF_DAEMONS_STOP_DELAY_USEC 500000
#define BTLD_STOP_DELAY_SEC 1

#define PROPERTY_CHECK_TIMEOUT_SECS 10
#define PROPERTY_CHECK_TIMEOUT_RETRY_COUNT ((PROPERTY_CHECK_TIMEOUT_SECS * 1000000) / PROPERTY_CHECK_DELAY_US)
#endif

#define MIN(x,y) (((x)<(y))?(x):(y))

static int rfkill_id = -1;
static char *rfkill_state_path = NULL;

#ifdef BT_ALT_STACK
static int retry_cnt = 0;


//
// START - FM & BT ON/OFF handling
//
// Implementation of new methods of enable/disable for BT and FM
//
typedef enum {
	BTOFF_FMOFF,
	BTON_FMOFF,
	BTOFF_FMON,
	BTON_FMON
} eBT_FM_STATE;

// FM and BT state action
typedef enum {
	BT_OFF,
	BT_ON,
	FM_OFF,
	FM_ON
} eBT_FM_STATE_ACTION;

#define BRCM_PROPERTY_BT_ACTIVATION "service.brcm.bt.activation"

// forward declaration of state machine routines
extern int BTOFF_FMOFF_handling(eBT_FM_STATE_ACTION st);
extern int BTON_FMOFF_handling(eBT_FM_STATE_ACTION st);
extern int BTOFF_FMON_handling(eBT_FM_STATE_ACTION st);
extern int BTON_FMON_handling(eBT_FM_STATE_ACTION st);


// Mutex to handle concurrent access to the state machine
static pthread_mutex_t bt_on_off_state_mutex;
static int bt_on_off_mutex_initialized = 0;
static volatile eBT_FM_STATE bt_current_state = BTOFF_FMOFF;
#define BT_LOCK_MUTEX() { \
				if (!bt_on_off_mutex_initialized) \
				{ \
					bt_on_off_mutex_initialized = 1; \
					pthread_mutex_init(&bt_on_off_state_mutex, NULL); \
				} \
				pthread_mutex_lock(&bt_on_off_state_mutex); \
			}


#define BT_UNLOCK_MUTEX() { \
				pthread_mutex_unlock(&bt_on_off_state_mutex); \
			  }

typedef int (*pFunct_ON_OFF_handling) (eBT_FM_STATE_ACTION st);
// State machine function pointer, default state BT and FM are OFF
const pFunct_ON_OFF_handling BT_FM_state_handling[] = {
	BTOFF_FMOFF_handling,
	BTON_FMOFF_handling,
	BTOFF_FMON_handling,
	BTON_FMON_handling
	};

//
// END - FM & BT ON/OFF handling
//
#endif


#ifdef BT_ALT_STACK
int dtun_property_is_active(char *property) {
    char value[PROPERTY_VALUE_MAX];

    /* default if not set it 0 */
    property_get(property, value, "0");

    LOGV("dtun_property_is_active : %s=%s\n", property, value);

    if (strcmp(value, "1") == 0) {
        return 1;
    }
    return 0;
}
#else
int dtun_property_is_active(char *property) {return 1;}
#endif

static int init_rfkill() {
    char path[64];
    char buf[16];
    int fd;
    int sz;
    int id;
    for (id = 0; ; id++) {
        snprintf(path, sizeof(path), "/sys/class/rfkill/rfkill%d/type", id);
        fd = open(path, O_RDONLY);
        if (fd < 0) {
            LOGW("open(%s) failed: %s (%d)\n", path, strerror(errno), errno);
            return -1;
        }
        sz = read(fd, &buf, sizeof(buf));
        close(fd);
        if (sz >= 9 && memcmp(buf, "bluetooth", 9) == 0) {
            rfkill_id = id;
            break;
        }
    }

    asprintf(&rfkill_state_path, "/sys/class/rfkill/rfkill%d/state", rfkill_id);
    return 0;
}

static int check_bluetooth_power() {
    int sz;
    int fd = -1;
    int ret = -1;
    char buffer;

/*
    // notify always on if no rfkill support
    if (is_rfkill_disabled())
       return 1;
*/
    if (rfkill_id == -1) {
        if (init_rfkill()) goto out;
    }

    fd = open(rfkill_state_path, O_RDONLY);
    if (fd < 0) {
        LOGE("open(%s) failed: %s (%d)", rfkill_state_path, strerror(errno),
             errno);
        goto out;
    }
    sz = read(fd, &buffer, 1);
    if (sz != 1) {
        LOGE("read(%s) failed: %s (%d)", rfkill_state_path, strerror(errno),
             errno);
        goto out;
    }

    switch (buffer) {
    case '1':
        ret = 1;
        break;
    case '0':
        ret = 0;
        break;
    }

out:
    if (fd >= 0) close(fd);
    return ret;
}

static int set_bluetooth_power(int on) {
    int sz;
    int fd = -1;
    int ret = -1;
    const char buffer = (on ? '1' : '0');

    if (rfkill_id == -1) {
        if (init_rfkill()) goto out;
    }

    fd = open(rfkill_state_path, O_WRONLY);
    if (fd < 0) {
        LOGE("open(%s) for write failed: %s (%d)", rfkill_state_path,
             strerror(errno), errno);
        goto out;
    }
    sz = write(fd, &buffer, 1);
    if (sz < 0) {
        LOGE("write(%s) failed: %s (%d)", rfkill_state_path, strerror(errno),
             errno);
        goto out;
    }
    ret = 0;

out:
    if (fd >= 0) close(fd);
    return ret;
}

static inline int create_hci_sock() {
    int sk = socket(AF_BLUETOOTH, SOCK_RAW, BTPROTO_HCI);
    if (sk < 0) {
        LOGE("Failed to create bluetooth hci socket: %s (%d)",
             strerror(errno), errno);
    }
    return sk;
}

#ifdef BT_ALT_STACK
///////////////////////////////////////////////////////////////////
//
int bt_start_daemons(eBT_FM_STATE_ACTION action_state) {

    LOGV(__FUNCTION__);

    int ret = -1;

    if (set_bluetooth_power(1) < 0) goto out;

    // Reset all application startup properties
    LOGI("$#$#$#$#$# Stop btld before start it what ever!");
    property_set("ctl.stop", "btld");
    property_set(DTUN_PROPERTY_SERVER_ACTIVE, "0");
    property_set(DTUN_PROPERTY_HCID_ACTIVE, "0");
    property_set(DTUN_PROPERTY_OBEXD_ACTIVE, "0");
    property_set("service.brcm.bt.btld", "0");



    LOGI("$#$#$#$#$# Start btld...");
    if (property_set("ctl.start", "btld") < 0) {
        LOGE("Failed to start btld");
        goto out;
    }

    retry_cnt=PROPERTY_CHECK_TIMEOUT_RETRY_COUNT;

    while (retry_cnt-- && (dtun_property_is_active(DTUN_PROPERTY_SERVER_ACTIVE)==0))
        usleep(PROPERTY_CHECK_DELAY_US);

      LOGV("BTLD start retry count %d/%d", PROPERTY_CHECK_TIMEOUT_RETRY_COUNT-retry_cnt, PROPERTY_CHECK_TIMEOUT_RETRY_COUNT);

    if (retry_cnt == 0)
    {
        LOGE("btld start timed out");
        goto out;
    }


    LOGI("$#$#$#$#$# Start bluetoothd...");
    if (property_set("ctl.start", "bluetoothd") < 0) {
        LOGE("Failed to start bluetoothd");
        goto out;
    }

    retry_cnt=PROPERTY_CHECK_TIMEOUT_RETRY_COUNT;

    while (retry_cnt-- && (dtun_property_is_active(DTUN_PROPERTY_HCID_ACTIVE)==0) )
        usleep(PROPERTY_CHECK_DELAY_US);

    LOGV("HCID start retry count %d/%d", PROPERTY_CHECK_TIMEOUT_RETRY_COUNT-retry_cnt, PROPERTY_CHECK_TIMEOUT_RETRY_COUNT);

    if (retry_cnt == 0)
    {
        LOGE("bluetooth start timed out");
        goto out;
    }

    ret = 0;

out:
    return ret;
}



///////////////////////////////////////////////////////////////////
//
int bt_stop_daemons(void) {

    LOGV(__FUNCTION__);

    int ret = -1;

    // stop bluetoothd daemon
    LOGI("$#$#$#$# Stopping bluetoothd...");
    if (property_set("ctl.stop", "bluetoothd") < 0) {
        LOGE("Failed to stop bluetoothd");
        goto out;
    }

    retry_cnt=PROPERTY_CHECK_TIMEOUT_RETRY_COUNT;

    // wait until both hcid and obexd is down
    while (retry_cnt-- && (dtun_property_is_active(DTUN_PROPERTY_HCID_ACTIVE)==1) )
        usleep(PROPERTY_CHECK_DELAY_US);
	
    if (retry_cnt == 0)
    {
        LOGE("bluetoothd stop timed out");
        goto out;
    }

    LOGI("$#$#$#$#$# Stopping btld...");

    if (property_set("ctl.stop", "btld") < 0) {
        LOGE("Failed to start btld");
        goto out;
    }

    retry_cnt=PROPERTY_CHECK_TIMEOUT_RETRY_COUNT;

    // wait until btld is down
    while (retry_cnt-- && (dtun_property_is_active(DTUN_PROPERTY_SERVER_ACTIVE)==1))
        usleep(PROPERTY_CHECK_DELAY_US);

    if (retry_cnt == 0)
    {
        LOGE("btld stop timed out");
        goto out;
    }

    if (set_bluetooth_power(0) < 0) {
        goto out;
    }

    ret = 0;

out:
    return ret;
}





///////////////////////////////////////////////////////////////////
// BTOFF_FMOFF_handling
//
// On entry the current state is BT_OFF and FM_OFF
int BTOFF_FMOFF_handling(eBT_FM_STATE_ACTION st)
{
    // Only BT_ON and FM_ON are handled in this state
    LOGI("$#$#$#$# BTOFF_FMOFF_handling");
    BT_LOCK_MUTEX()

    switch(st) {
        case BT_ON:
            // load btld for BT
	    LOGI("$#$#$#$# BTOFF_FMOFF_handling : receiving BT_ON");
            // Ask btld to activate BT functionality 
            property_set(BRCM_PROPERTY_BT_ACTIVATION, "1");
            bt_start_daemons(BT_ON);
            bt_current_state = BTON_FMOFF;
            LOGI("$#$#$#$# New state is BTON_FMOFF_handling");
            break;
        case FM_ON:
            // load btld for FM
            LOGI("$#$#$#$# BTOFF_FMOFF_handling : receiving FM_ON");
            property_set(BRCM_PROPERTY_BT_ACTIVATION, "0");
            bt_start_daemons(FM_ON);
            bt_current_state = BTOFF_FMON;
            LOGI("$#$#$#$# New state is BTOFF_FMON_handling");
            break;
        default:
            break;
    }
    BT_UNLOCK_MUTEX()
    return 0;
}


///////////////////////////////////////////////////////////////////
// BTON_FMOFF_handling
//
// On entry the current state is BT_ON and FM_OFF
int BTON_FMOFF_handling(eBT_FM_STATE_ACTION st)
{
    // Only BT_OFF and FM_ON are handled in this state
    LOGI("$#$#$#$# BTON_FMOFF_handling");

    BT_LOCK_MUTEX()
    switch(st) {
        case BT_OFF:
            // FM is off so unload btld
            LOGI("$#$#$#$# BTON_FMOFF_handling : receiving BT_OFF");
            bt_stop_daemons();
            property_set(BRCM_PROPERTY_BT_ACTIVATION, "0");
            bt_current_state = BTOFF_FMOFF;
            LOGI("$#$#$#$# New state is BTOFF_FMOFF_handling");
            break;
        case FM_ON:
            // as BT is on so btld is already loaded
            LOGI("$#$#$#$# BTON_FMOFF_handling : receiving FM_ON");
            // btld has been loaded, just update the state machine state;
            bt_current_state = BTON_FMON;
            LOGI("$#$#$#$# New state is BTON_FMON_handling");
            break;
        default:
            break;
    }
    BT_UNLOCK_MUTEX()
    return 0;
}

///////////////////////////////////////////////////////////////////
// BTOFF_FMON_handling
//
// On entry the current state is BT_OFF and FM_ON
int BTOFF_FMON_handling(eBT_FM_STATE_ACTION st)
{
    // Only BT_ON and FM_OFF are handled in this state
    LOGI("$#$#$#$# BTOFF_FMON_handling");
    BT_LOCK_MUTEX()
    switch(st) {
        case BT_ON:
            // as FM is on and btld is already loaded, so just initialize BT
            LOGI("$#$#$#$# BTOFF_FMON_handling : receiving BT_ON");
            // Please don't change the order of these calls
            property_set(BRCM_PROPERTY_BT_FUNCTION_ACTIVATED, "0");
            property_set(BRCM_PROPERTY_BT_ACTIVATION, "1");
            retry_cnt = PROPERTY_CHECK_TIMEOUT_RETRY_COUNT;
            while (retry_cnt-- && (dtun_property_is_active(BRCM_PROPERTY_BT_FUNCTION_ACTIVATED)==1) )
                usleep(PROPERTY_CHECK_DELAY_US);
            // End- CK20090820
            bt_current_state = BTON_FMON;
            LOGI("$#$#$#$# New state is BTON_FMON_handling");
            break;
        case FM_OFF:
            // as BT is off so stop bt dameons
            LOGI("$#$#$#$# BTOFF_FMON_handling : receiving FM_OFF");
            bt_stop_daemons();
            property_set(BRCM_PROPERTY_BT_ACTIVATION, "0");
            bt_current_state = BTOFF_FMOFF;
            LOGI("$#$#$#$# New state is BTOFF_FMOFF_handling");
            break;
        default:
            break;
    }
    BT_UNLOCK_MUTEX()
    return 0;
}

///////////////////////////////////////////////////////////////////
// BTON_FMON_handling
//
// On entry the current state is BT_ON and FM_ON
int BTON_FMON_handling(eBT_FM_STATE_ACTION st)
{
    // Only BT_OFF and FM_OFF are handled in this state
    LOGI("$#$#$#$# BTON_FMON_handling");
    BT_LOCK_MUTEX()
    switch(st) {
        case BT_OFF:
            // as FM is still on, so keep btld loaded
            LOGI("$#$#$#$# BTON_FMON_handling : receiving BT_OFF");
            property_set(BRCM_PROPERTY_BT_ACTIVATION, "0");
            // Start - CK20090820 - Wait for BT functionality dis-activation ready
            retry_cnt=PROPERTY_CHECK_TIMEOUT_RETRY_COUNT;
            while (retry_cnt-- && (dtun_property_is_active(BRCM_PROPERTY_BT_FUNCTION_ACTIVATED)==0) )
                usleep(PROPERTY_CHECK_DELAY_US);
            // End- CK20090820
            bt_current_state = BTOFF_FMON;
            LOGI("$#$#$#$# New state is BTOFF_FMON_handling");
            break;
        case FM_OFF:
        // as BT is still on, so keep btld loaded
            LOGI("$#$#$#$# BTON_FMON_handling : receiving FM_OFF");
            // BT is still on so just update the state machine stade
            bt_current_state = BTON_FMOFF;
            LOGI("$#$#$#$# New state is BTON_FMOFF_handling");
            break;
        default:
            break;
    }
    BT_UNLOCK_MUTEX()
    return 0;
}
#endif //BT_ALT_STACK

int bt_enable() {
    LOGI(__FUNCTION__);

    int ret = -1;
    int hci_sock = -1;

#ifndef BT_ALT_STACK
    int attempt;

    if (set_bluetooth_power(1) < 0) goto out;

    LOGI("Starting hciattach daemon");
    if (property_set("ctl.start", "hciattach") < 0) {
        LOGE("Failed to start hciattach");
        goto out;
    }

    // Try for 10 seconds, this can only succeed once hciattach has sent the
    // firmware and then turned on hci device via HCIUARTSETPROTO ioctl
    for (attempt = 1000; attempt > 0;  attempt--) {
        hci_sock = create_hci_sock();
        if (hci_sock < 0) goto out;

        if (!ioctl(hci_sock, HCIDEVUP, HCI_DEV_ID)) {
            break;
        }
        close(hci_sock);
        usleep(10000);  // 10 ms retry delay
    }
    if (attempt == 0) {
        LOGE("%s: Timeout waiting for HCI device to come up", __FUNCTION__);
        goto out;
    }

    LOGI("Starting bluetoothd daemon");
    if (property_set("ctl.start", "bluetoothd") < 0) {
        LOGE("Failed to start bluetoothd");
        goto out;
    }
    sleep(HCID_START_DELAY_SEC);

    ret = 0;

#else

    ret = BT_FM_state_handling[bt_current_state](BT_ON);

#endif //BT_ALT_STACK
out:
   if (hci_sock >= 0) close(hci_sock);
   return ret;

}

int bt_disable() {
    LOGI(__FUNCTION__);

    int ret = -1;
    int hci_sock = -1;

#ifndef BT_ALT_STACK

    LOGI("Stopping bluetoothd daemon");
    if (property_set("ctl.stop", "bluetoothd") < 0) {
        LOGE("Error stopping bluetoothd");
        goto out;
    }
    usleep(HCID_STOP_DELAY_USEC);

    hci_sock = create_hci_sock();
    if (hci_sock < 0) goto out;
    ioctl(hci_sock, HCIDEVDOWN, HCI_DEV_ID);

    LOGI("Stopping hciattach daemon");
    if (property_set("ctl.stop", "hciattach") < 0) {
        LOGE("Error stopping hciattach");
        goto out;
    }

    if (set_bluetooth_power(0) < 0) {
        goto out;
    }
    ret = 0;

#else

    ret = BT_FM_state_handling[bt_current_state](BT_OFF);

#endif
out:
    if (hci_sock >= 0) close(hci_sock);
    return ret;
}

int bt_is_enabled() {
    LOGI(__FUNCTION__);

    int hci_sock = -1;
    int ret = -1;
    struct hci_dev_info dev_info;

    // Check power first
    ret = check_bluetooth_power();
    if (ret == -1 || ret == 0) goto out;

    ret = -1;

    // Power is on, now check if the HCI interface is up
    hci_sock = create_hci_sock();
    if (hci_sock < 0) goto out;

    dev_info.dev_id = HCI_DEV_ID;
    if (ioctl(hci_sock, HCIGETDEVINFO, (void *)&dev_info) < 0) {
        ret = 0;
        goto out;
    }

    ret = hci_test_bit(HCI_UP, &dev_info.flags);

out:
    if (hci_sock >= 0) close(hci_sock);
    return ret;
}

int ba2str(const bdaddr_t *ba, char *str) {
    return sprintf(str, "%2.2X:%2.2X:%2.2X:%2.2X:%2.2X:%2.2X",
                ba->b[5], ba->b[4], ba->b[3], ba->b[2], ba->b[1], ba->b[0]);
}

int str2ba(const char *str, bdaddr_t *ba) {
    int i;
    for (i = 5; i >= 0; i--) {
        ba->b[i] = (uint8_t) strtoul(str, &str, 16);
        str++;
    }
    return 0;
}

#ifdef BT_ALT_STACK
int fm_enable() {

    LOGI(__FUNCTION__);
	return BT_FM_state_handling[bt_current_state](FM_ON);
}

int fm_disable() {

    LOGI(__FUNCTION__);
	return BT_FM_state_handling[bt_current_state](FM_OFF);
}
#endif

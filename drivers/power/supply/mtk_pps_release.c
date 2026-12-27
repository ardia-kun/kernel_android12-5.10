// SPDX-License-Identifier: GPL-2.0-only
/*
 * Leave the PPS mode of a USB PD charger when nothing uses it.
 *
 * To find out what a charger is capable of, MediaTek's PD adapter driver
 * switches it to PPS, and leaves it to the PE4 or PE5 algorithm to switch it
 * back. If that algorithm never runs, e.g., because the phone lacks the charge
 * pump, the charger stays in PPS until it is unplugged. PPS has to be requested
 * again every couple of seconds, so the Type-C driver holds a wakeup source
 * (pd_pps_request_wake_lock) all that time and the system cannot suspend.
 *
 * Go back to the default policy in that case, the one that is used with
 * chargers without PPS. The PD algorithm then gets the voltage it asks for
 * from a fixed PDO, which needs no keep-alive.
 *
 * Those drivers are only available as prebuilt modules, hence the lookups. This
 * does nothing unless all of the functions exist.
 *
 * /sys/module/mtk_pps_release/parameters/
 *   enabled   Y or N
 *   released  how often PPS was left since boot
 */

#define pr_fmt(fmt) "mtk_pps_release: " fmt

#include <linux/err.h>
#include <linux/init.h>
#include <linux/kallsyms.h>
#include <linux/kernel.h>
#include <linux/moduleparam.h>
#include <linux/notifier.h>
#include <linux/power_supply.h>
#include <linux/string.h>
#include <linux/workqueue.h>

#define BATTERY_NAME	"battery"
#define CHARGER_NAME	"mtk-master-charger"
#define TCPC_NAME	"type_c_port0"

/* enum dpm_charging_policy */
#define POLICY_MASK	0x0f
#define POLICY_PPS	4

/* The algorithms get this long to start after PPS was switched on */
#define FIRST_CHECK	(20 * HZ)
#define SECOND_CHECK	(10 * HZ)
/* Give up if something keeps switching PPS on */
#define MAX_TRIES	3

struct tcpc_device;
struct tcp_dpm_event_cb_data;
struct chg_alg_device;

static struct tcpc_device *(*get_tcpc)(const char *name);
static u8 (*get_policy)(struct tcpc_device *tcpc);
static int (*reset_policy)(struct tcpc_device *tcpc,
			   const struct tcp_dpm_event_cb_data *data);
static struct chg_alg_device *(*get_alg)(const char *name);
static int (*alg_is_running)(struct chg_alg_device *alg);

static const char * const pps_algs[] = { "pe5", "pe45", "pe4" };

static bool enabled = true;
module_param(enabled, bool, 0644);
static unsigned int released;
module_param(released, uint, 0444);

/* only used by the work */
static struct tcpc_device *tcpc;
static struct chg_alg_device *algs[ARRAY_SIZE(pps_algs)];
static bool seen;
static unsigned int tries;

static void release_fn(struct work_struct *work);
static DECLARE_DELAYED_WORK(release_work, release_fn);

static bool __nocfi find_driver(void)
{
	int i;

	if (tcpc)
		return true;

	get_tcpc = (void *)kallsyms_lookup_name("tcpc_dev_get_by_name");
	get_policy = (void *)kallsyms_lookup_name("tcpm_inquire_pd_charging_policy");
	reset_policy = (void *)kallsyms_lookup_name("tcpm_reset_pd_charging_policy");
	get_alg = (void *)kallsyms_lookup_name("get_chg_alg_by_name");
	alg_is_running = (void *)kallsyms_lookup_name("chg_alg_is_algo_running");
	if (!get_tcpc || !get_policy || !reset_policy || !get_alg ||
	    !alg_is_running) {
		pr_info_once("no supported Type-C driver\n");
		return false;
	}

	/* These take references, which are kept as the modules stay loaded */
	for (i = 0; i < ARRAY_SIZE(algs); i++)
		if (!algs[i])
			algs[i] = get_alg(pps_algs[i]);
	tcpc = get_tcpc(TCPC_NAME);

	return tcpc;
}

static bool __nocfi pps_is_unused(void)
{
	int i;

	if ((get_policy(tcpc) & POLICY_MASK) != POLICY_PPS)
		return false;

	for (i = 0; i < ARRAY_SIZE(algs); i++)
		if (algs[i] && alg_is_running(algs[i]) > 0)
			return false;

	return true;
}

static bool charger_is_online(void)
{
	struct power_supply *psy = power_supply_get_by_name(CHARGER_NAME);
	union power_supply_propval online = {};
	int ret;

	if (!psy)
		return false;
	ret = power_supply_get_property(psy, POWER_SUPPLY_PROP_ONLINE, &online);
	power_supply_put(psy);

	return !ret && online.intval;
}

static void __nocfi release_fn(struct work_struct *work)
{
	int ret;

	if (!charger_is_online()) {
		seen = false;
		tries = 0;
		return;
	}

	if (!READ_ONCE(enabled) || tries >= MAX_TRIES || !find_driver() ||
	    !pps_is_unused()) {
		seen = false;
		return;
	}

	/* An algorithm may be about to start, so look twice */
	if (!seen) {
		seen = true;
		schedule_delayed_work(&release_work, SECOND_CHECK);
		return;
	}

	seen = false;
	tries++;
	ret = reset_policy(tcpc, NULL);
	if (ret) {
		pr_warn("cannot leave PPS: %d\n", ret);
	} else {
		released++;
		pr_info("PPS is not used, back to the default policy\n");
	}
}

static int release_notify(struct notifier_block *nb, unsigned long event,
			  void *data)
{
	struct power_supply *psy = data;

	/*
	 * The charger only reports when it is plugged in or out, the battery
	 * does regularly. This does nothing if the work is pending already.
	 */
	if (event == PSY_EVENT_PROP_CHANGED &&
	    (!strcmp(psy->desc->name, CHARGER_NAME) ||
	     !strcmp(psy->desc->name, BATTERY_NAME)))
		schedule_delayed_work(&release_work, FIRST_CHECK);

	return NOTIFY_OK;
}

static struct notifier_block release_nb = {
	.notifier_call = release_notify,
};

static int __init mtk_pps_release_init(void)
{
	return power_supply_reg_notifier(&release_nb);
}
late_initcall(mtk_pps_release_init);

// Included only by the equipped swarm probe. All objects are read on UnityMain.
#define INVENTORY_NS "Assets.Scripts.Inventory__Items__Pickups."
#define STATS_NS "Assets.Scripts.Saves___Serialization.Progression.Stats"
static void *game_image, *inv_class;
static const char *sources[] = {
    "FireStaff",   "Aura",         "LightningStaff",     "Rockets",
    "MoldyCheese", "LightningOrb", "UnstableTransfusion"};
static void *call(void *cls, void *instance, const char *name, int n,
                  void **args, bool *ok) {
  if (!*ok)
    return NULL;
  void *fn = cls ? method(cls, name, n) : NULL, *err = NULL;
  void *v = fn ? invoke(fn, instance, args, &err) : NULL;
  if (!fn || err) {
    printf("[kit] failed %s\n", name);
    *ok = false;
    return NULL;
  }
  return v;
}
static int read_int(void *cls, void *instance, const char *name, int *id,
                    bool *ok) {
  void *v = call(cls, instance, name, id ? 1 : 0, (void *[]){id}, ok);
  if (!v) {
    *ok = false;
    return -1;
  }
  return *(int *)unbox(v);
}
static bool equip(void *inv, int cap, int stacks) {
  disable_xp(game_image);
  void *dm = find(game_image, "", "DataManager"),
       *wd = find(game_image, "", "WeaponData");
  void *wc = find(game_image, INVENTORY_NS "Weapons", "WeaponInventory");
  void *ic = find(game_image, INVENTORY_NS "Items", "ItemInventory");
  if (!dm || !wd || !wc || !ic)
    return false;
  void *di = field(dm, "Instance"), *wf = field(inv_class, "weaponInventory"),
       *it = field(inv_class, "itemInventory");
  if (!di || !wf || !it)
    return false;
  void *data = NULL, *weapons = NULL, *items = NULL;
  sget(di, &data);
  get(inv, wf, &weapons);
  get(inv, it, &items);
  if (!data || !weapons || !items)
    return false;
  int ids[] = {0, 4, 9, 11, 13, 17, 61};
  bool ok = true;
  for (int i = 0; i < 4; i++) {
    int id = ids[i], rare = 3;
    void *weapon = call(dm, data, "GetWeapon", 1, (void *[]){&id}, &ok);
    if (!weapon)
      return false;
    int max = read_int(wd, weapon, "GetMaxLevel", NULL, &ok);
    int level = read_int(wc, weapons, "GetWeaponLevel", &id, &ok);
    if (!ok || max < 1 || max > 100)
      return false;
    int goal = cap && cap < max ? cap : max;
    while (level < goal) {
      void *offer =
          level ? call(wd, weapon, "GetUpgradeOffer", 1, (void *[]){&rare}, &ok)
                : NULL;
      if (level && !offer)
        return false;
      call(wc, weapons, "AddWeapon", 2, (void *[]){weapon, offer}, &ok);
      int next = read_int(wc, weapons, "GetWeaponLevel", &id, &ok);
      if (!ok || next <= level)
        return false;
      level = next;
    }
    printf("[kit] %s level=%d max=%d\n", sources[i], level, max);
  }
  for (int i = 4; i < 7; i++) {
    int id = ids[i];
    for (int j = 0; j < stacks; j++)
      call(ic, items, "AddItem", 1, (void *[]){&id}, &ok);
    int count = read_int(ic, items, "GetAmount", &id, &ok);
    printf("[kit] %s count=%d\n", sources[i], count);
    if (!ok || count < stacks)
      return false;
  }
  return true;
}
static void damage_report(void) {
  void *(*klass)(void *) = (void *)so_sym(g_il2cpp, "il2cpp_object_get_class");
  void *(*str)(const char *) = (void *)so_sym(g_il2cpp, "il2cpp_string_new");
  void *stats = find(game_image, STATS_NS, "RunStats"),
       *ds = find(game_image, STATS_NS, "DamageSource");
  if (!stats || !ds || !klass || !str)
    return;
  void *sf = field(stats, "damageSources"), *df = field(ds, "damage"),
       *dict = NULL;
  if (!sf || !df)
    return;
  sget(sf, &dict);
  if (!dict)
    return;
  bool ok = true;
  for (int i = 0; i < 7; i++) {
    void *key = str(sources[i]), *obj = NULL;
    void *v =
        call(klass(dict), dict, "TryGetValue", 2, (void *[]){key, &obj}, &ok);
    if (!v)
      return;
    float damage = 0;
    if (obj && *(unsigned char *)unbox(v))
      get(obj, df, &damage);
    printf("[damage] %s=%.1f\n", sources[i], damage);
  }
}

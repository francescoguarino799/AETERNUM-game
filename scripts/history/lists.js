// Province id lists used by several modules.
'use strict';

// Russia east of the Urals (Siberia and the Far East) belongs to the Asian census.
const RUS_EAST = ['rus_tyumen', 'rus_kurgan', 'rus_omsk', 'rus_novosibirsk', 'rus_tomsk', 'rus_kemerovo', 'rus_altay', 'rus_gorno_altay',
  'rus_tuva', 'rus_khakass', 'rus_krasnoyarsk', 'rus_irkutsk', 'rus_buryat', 'rus_chita', 'rus_amur', 'rus_yevrey', 'rus_khabarovsk',
  'rus_primor_ye', 'rus_sakhalin', 'rus_kamchatka', 'rus_maga_buryatdan', 'rus_chukchi_autonomous_okrug', 'rus_sakha_yakutia',
  'rus_yamal_nenets', 'rus_khanty_mansiy'];
const RUS_WEST = ['rus_pskov', 'rus_krasnodar', 'rus_karachay_cherkess', 'rus_kabardin_balkar', 'rus_north_ossetia', 'rus_ingush', 'rus_chechnya',
  'rus_dagestan', 'rus_murmansk', 'rus_karelia', 'rus_leningrad', 'rus_kaliningrad', 'rus_smolensk', 'rus_bryansk', 'rus_kursk', 'rus_belgorod',
  'rus_voronezh', 'rus_rostov', 'rus_chelyabinsk', 'rus_orenburg', 'rus_saratov', 'rus_astrakhan', 'rus_volgograd', 'rus_crimea', 'rus_nenets',
  'rus_city_of_st_petersburg', 'rus_arkhangel_sk', 'rus_kalmyk', 'rus_bashkortostan', 'rus_sverdlovsk', 'rus_lipetsk', 'rus_tambov', 'rus_tatarstan',
  'rus_ul_yanovsk', 'rus_penza', 'rus_orel', 'rus_mordovia', 'rus_kaluga', 'rus_kostroma', 'rus_yaroslavl', 'rus_vladimir', 'rus_ryazan', 'rus_ivanovo',
  'rus_nizhegorod', 'rus_tula', 'rus_chuvash', 'rus_vologda', 'rus_novgorod', 'rus_tver', 'rus_moskovskaya', 'rus_moskva', 'rus_mariy_el', 'rus_kirov',
  'rus_udmurt', 'rus_komi', 'rus_perm', 'rus_samara', 'rus_stavropol', 'rus_adygey'];
// Northern Mexico (Aridoamerica and the north-west) belongs to the North American census.
const MEX_NORTH = ['mex_sonora', 'mex_baja_california', 'mex_baja_california_sur', 'mex_chihuahua', 'mex_coahuila', 'mex_nuevo_leon', 'mex_tamaulipas',
  'mex_sinaloa', 'mex_durango', 'mex_zacatecas', 'mex_san_luis_potosi', 'mex_aguascalientes'];

module.exports = { RUS_EAST, RUS_WEST, MEX_NORTH };

// Identity alone is not evidence of a valid current weight.
export function weightStatus(data, connected) {
 if (!connected) return 'Box offline · showing the last reported state';
 if (data.platformEmpty) return 'Platform empty · no spool bound';
 if (data.spoolChanging) return 'Changing spool · waiting for removal or tag confirmation';
 if (!data.spoolBound) return 'Identify a spool to start live weighing';
 if (!data.gramsLive) return 'Spool identity retained · current weight unavailable';
 return data.tagPresent ? 'Spool identified · weighing active' : 'Tag out of range · weighing continues for the identified spool';
}

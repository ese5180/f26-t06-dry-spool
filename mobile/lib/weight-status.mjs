// Use the scale's confirmed empty flag. RF contact can disappear on each turn.
export function spoolView(box) {
 if (box.platformEmpty) return 'empty';
 if (box.earlyIdentity && !box.spoolChanging && box.boundUid && !box.spoolBound) return 'identified';
 if (box.bindingSupported && (box.spoolChanging || !box.spoolBound)) return 'pending';
 return 'loaded';
}

export function weightReading(box, online) {
 const view = spoolView(box);
 if (view === 'empty') return {name:'Filament left', placeholder:'No spool'};
 if (view === 'identified') return {name:'Filament left', placeholder:box.nfc?.state === 'blank' ? 'No tag profile' : 'Awaiting stable weight'};
 if (view === 'pending' || (online && !box.gramsLive && box.bindingSupported)) {
   return {name:'Filament left', placeholder:'Awaiting reading'};
 }
 return {name:online && box.gramsLive ? 'Filament left' : 'Last confirmed weight', value:box.grams, unit:'g'};
}

export function visibleProfile(box, profile) {
 const view = spoolView(box);
 if (view === 'empty') return null;
 if (view === 'pending') {
   if (!box.spoolChanging && !box.nfc?.uid && box.mountId && profile?.mountId === box.mountId) return profile;
   if (box.earlyIdentity) return null;
   // A new blank tag can receive a profile before it has a weighing baseline.
   return !box.spoolChanging && ['ready','blank'].includes(box.nfc?.state) && box.nfc.uid && profile?.tagUid === box.nfc.uid ? profile : null;
 }
 if (box.earlyIdentity && box.boundUid && profile?.tagUid !== box.boundUid) return null;
 if (box.bindingSupported && profile?.tagUid && box.boundUid !== profile.tagUid) return null;
 return profile;
}

// RF loss can remove the tag report while the scale still has the same binding.
export function retainBoundProfile(box, previous) {
 if (!box.boundUid || !['identified','loaded'].includes(spoolView(box)) ||
     previous?.serial !== box.serial || !previous || !['identified','loaded'].includes(spoolView(previous)) ||
     previous.boundUid !== box.boundUid) return box;
 let spool = box.spool;
 const prior = previous.spool;
 if (prior?.tagUid === box.boundUid && (!spool || spool.tagUid !== box.boundUid ||
     (spool.identityOnly && prior.material === spool.material && prior.colorHex === spool.colorHex))) spool = prior;
 const tagSavedG = box.tagWeightObserved ? box.tagSavedG : previous.tagSavedG;
 return {...box, spool, tagSavedG};
}

// Identity alone is not evidence of a valid current weight.
export function weightStatus(data, connected) {
 if (!connected) return 'Box offline · showing the last reported state';
 if (data.platformEmpty) return 'Platform empty · no spool bound';
 if (data.boundUid && data.nfc?.uid === data.boundUid && data.nfc.state === 'blank') return 'Blank tag · add a filament profile';
 if (spoolView(data) === 'identified') return 'Spool identified · waiting for a stable weight';
 if (data.earlyIdentity && !data.spoolBound && (data.mountId || data.spoolChanging)) return 'Identifying spool…';
 if (data.spoolChanging) return 'Changing spool · waiting for removal or tag confirmation';
 if (!data.spoolBound) return 'Identify a spool to start live weighing';
 if (data.tareInvalid) return 'Empty spool weight exceeds the scale reading. Check the tare and write the correction to the tag.';
 if (!data.gramsLive) return 'Spool identity retained · current weight unavailable';
 return data.tagPresent ? 'Spool identified · weighing active' : 'Tag out of range · weighing continues for the identified spool';
}

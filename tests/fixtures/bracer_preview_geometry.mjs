import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
const source=readFileSync(new URL('../../modules/dock_folders/main_ui.js',import.meta.url),'utf8');
const helpers=source.slice(source.indexOf('  function cuffShape('),source.indexOf('  function cuffFree('));
const rails=source.slice(source.indexOf('  const RAIL_NAMES='),source.indexOf('  // A rail drawn as one side'));
const {spot,frame,handleRail}=new Function(helpers+rails+';return {spot:cuffSpot,frame:cuffButtonFrame,handleRail:cuffHandleFace};')();
const cases=JSON.parse(readFileSync(process.argv[2],'utf8'));
assert.equal(cases.length,144);
for(const sample of cases){
  const projected=frame(spot(sample.wrist,'home'),sample.wrist,'home');
  for(const key of ['origin','face','up','across'])for(let axis=0;axis<3;axis++)
    assert.ok(Math.abs(projected[key][axis]-sample[key][axis])<2e-6,
      `${sample.wrist.hand}, tilt ${sample.wrist.tilt}, scale ${sample.wrist.bracerScale}: ${key}[${axis}] expected ${sample[key][axis]}, got ${projected[key][axis]}; ${JSON.stringify(sample.wrist)}`);
  // The handle's default rail (Bottom Inner) is the same rail in the headset and in the settings.
  assert.equal(handleRail({...sample.wrist,handleFace:-1}),sample.handleRail,`handle rail for ${JSON.stringify(sample.wrist)}`);
  const {up,across,face:normal}=projected;
  const cross=[across[1]*up[2]-across[2]*up[1],across[2]*up[0]-across[0]*up[2],across[0]*up[1]-across[1]*up[0]];
  assert.ok(cross.reduce((sum,v,i)=>sum+v*normal[i],0)>.999999,'the glyph plane faces the exterior');
}
console.log(`${cases.length} PC preview frames match native positions, normals, button artwork axes and handle rails`);

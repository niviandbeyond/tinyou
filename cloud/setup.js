// Runs only while the stack is made, changed or deleted, by hand or by Git sync.
// Runs once when the stack is created or updated: makes the notification key and the board's one-time code, and puts the page online.
const crypto = require('crypto');
const { SSMClient, GetParameterCommand, PutParameterCommand, DeleteParameterCommand } = require('@aws-sdk/client-ssm');
const { AmplifyClient, CreateDeploymentCommand, StartDeploymentCommand, GetJobCommand } = require('@aws-sdk/client-amplify');
const { DynamoDBClient } = require('@aws-sdk/client-dynamodb');
const { DynamoDBDocumentClient, PutCommand } = require('@aws-sdk/lib-dynamodb');
const { IoTClient, ListTargetsForPolicyCommand, DetachPolicyCommand, UpdateCertificateCommand, DeleteCertificateCommand } = require('@aws-sdk/client-iot');
const ssm = new SSMClient({}), amplify = new AmplifyClient({}), iot = new IoTClient({}), db = DynamoDBDocumentClient.from(new DynamoDBClient({}));
const { TABLE, POLICY, PUSH_KEY, APP, API } = process.env;
const FILES = /*FILES*/{};

async function publicKey() {
  let key;
  try { key = JSON.parse((await ssm.send(new GetParameterCommand({ Name: PUSH_KEY, WithDecryption: true }))).Parameter.Value); }
  catch (x) {
    if (x.name !== 'ParameterNotFound') throw x;
    key = crypto.generateKeyPairSync('ec', { namedCurve: 'P-256' }).privateKey.export({ format: 'jwk' });
    await ssm.send(new PutParameterCommand({ Name: PUSH_KEY, Type: 'SecureString', Value: JSON.stringify(key) }));
  }
  return Buffer.concat([Buffer.from([4]), Buffer.from(key.x, 'base64url'), Buffer.from(key.y, 'base64url')]).toString('base64url');
}

async function pagesOnline(files) {
  const map = Object.fromEntries(Object.entries(files).map(([n, b]) => [n, crypto.createHash('md5').update(b).digest('hex')]));
  const d = await amplify.send(new CreateDeploymentCommand({ appId: APP, branchName: 'main', fileMap: map }));
  for (const [name, body] of Object.entries(files)) { const r = await fetch(d.fileUploadUrls[name], { method: 'PUT', body }); if (!r.ok) throw new Error('upload of ' + name + ' answered ' + r.status); }
  await amplify.send(new StartDeploymentCommand({ appId: APP, branchName: 'main', jobId: d.jobId }));
  for (let i = 0; i < 60; i++) {
    const s = (await amplify.send(new GetJobCommand({ appId: APP, branchName: 'main', jobId: d.jobId }))).job.summary.status;
    if (s === 'SUCCEED') return;
    if (s === 'FAILED' || s === 'CANCELLED') throw new Error('the page did not go online: ' + s);
    await new Promise(r => setTimeout(r, 3000));
  }
  throw new Error('the page took too long');
}

async function newCode() {
  const set = 'abcdefghjkmnpqrstuvwxyz23456789'; let code = '';
  while (code.length < 20) { const b = crypto.randomBytes(1)[0] & 31; if (b < set.length) code += set[b]; }
  await db.send(new PutCommand({ TableName: TABLE, Item: { pk: 'meta', sk: 'code', hash: crypto.createHash('sha256').update(code).digest('base64url') } }));
  return new URL(API).hostname.split('.')[0] + '.' + new URL(API).hostname.split('.')[2] + '.' + code;            // the board makes the address from the first two parts
}

async function cleanUp() {
  await ssm.send(new DeleteParameterCommand({ Name: PUSH_KEY })).catch(x => { if (x.name !== 'ParameterNotFound') throw x; });
  for (const arn of (await iot.send(new ListTargetsForPolicyCommand({ policyName: POLICY }))).targets || []) {
    const certificateId = arn.split('/').pop();
    await iot.send(new UpdateCertificateCommand({ certificateId, newStatus: 'INACTIVE' }));
    await iot.send(new DetachPolicyCommand({ policyName: POLICY, target: arn }));
    await iot.send(new DeleteCertificateCommand({ certificateId, forceDelete: true }));
  }
}

exports.handler = async event => {
  const same = { PhysicalResourceId: event.PhysicalResourceId || 'tinyou-setup' }, kind = event.ResourceProperties.Kind; let status = 'SUCCESS', reason = '', data = {};
  try {
    if (event.RequestType === 'Delete') { if (kind === 'page') await cleanUp(); }
    else if (kind === 'page') {
      const files = Object.fromEntries(Object.entries(FILES).map(([n, b]) => [n, Buffer.from(b, 'base64')]));
      files['config.js'] = Buffer.from('self.TINYOU=' + JSON.stringify({ api: API, push: await publicKey() }) + ';\n');
      await pagesOnline(files);
    } else data.Code = await newCode();
  } catch (x) { console.error(x); status = 'FAILED'; reason = x.name + ': ' + x.message; }
  await fetch(event.ResponseURL, { method: 'PUT', headers: { 'content-type': '' }, body: JSON.stringify({ Status: status, Reason: reason.slice(0, 900), ...same, StackId: event.StackId, RequestId: event.RequestId, LogicalResourceId: event.LogicalResourceId, Data: data }) });
};

// How the calls of BrowserCall are answered.
addToLibrary({
  $ivSucceed__deps: ['ivWebCallDone'],
  $ivSucceed: (context, value, result) => {
    _ivWebCallDone(context, value, result);
  },

  $ivFail__deps: ['ivWebCallDone', '$stringToUTF8'],
  $ivFail: (context, value, error, why) => {
    // Never empty, which would mean that all is well.
    // 256 is BrowserCall::ERROR_SIZE.
    stringToUTF8(String(why?.message || why || 'failed'), error, 256);
    _ivWebCallDone(context, value, 0);
  },
});

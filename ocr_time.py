import onnxruntime as ort, numpy as np, time, sys
M=sys.argv[1]+"/models/"
def go(f,shape,**dims):
    o=ort.SessionOptions();o.enable_mem_pattern=False;o.log_severity_level=3
    s0=ort.InferenceSession(M+f,providers=["CPUExecutionProvider"]);i=s0.get_inputs()[0]
    for d,v in zip(i.shape,shape):
        if isinstance(d,str):o.add_free_dimension_override_by_name(d,v)
    s=ort.InferenceSession(M+f,o,providers=["DmlExecutionProvider"]);x=np.random.rand(*shape).astype(np.float32);T=[]
    for _ in range(25):t=time.time();y=s.run(None,{i.name:x})[0];T.append(time.time()-t)
    print(f,i.name,i.shape,"->",y.shape,"%.1f ms"%(np.median(T)*1000),"meta",{k:len(v) for k,v in s0.get_modelmeta().custom_metadata_map.items()})
go("ch_PP-OCRv4_det_infer.onnx",(1,3,1088,1920));go("ch_PP-OCRv4_det_infer.onnx",(1,3,736,1280));go("ch_PP-OCRv4_rec_infer.onnx",(1,3,48,320));go("ch_PP-OCRv4_rec_infer.onnx",(8,3,48,320))
